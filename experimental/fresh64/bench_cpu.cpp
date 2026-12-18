#define main fresh64_program_main
#include "fresh64.cpp"
#undef main
#include <chrono>
int main(){
    Machine m;
    m.pc=0x80000400; m.next=m.pc+4; m.r[1]=0x80000500;
    put(m.ram,0x500,0x1234,4);
    const u32 code[]={0x8c220000,0x00431821,0x1000fffd,0x00000000};
    for(unsigned i=0;i<4;++i)put(m.ram,0x400+4*i,code[i],4);
    constexpr unsigned n=20000000;
    const auto start=std::chrono::steady_clock::now();
    for(unsigned i=0;i<n;++i)m.step();
    const auto sec=std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count();
    demand(u32(m.r[3])==u32(u64(n/4)*0x1234),"benchmark result changed");
    std::cout<<n/sec/1e6<<" Msteps/s\\n";
}
