#include "rdp_resident_memory.hpp"
#include <iostream>
using namespace fresh64::rdp;
static void check(bool b,const char* message){if(!b)throw std::runtime_error(message);}
int main(){
    constexpr U32 c=0x100,z=0x200;
    ResidentMemory owner({c,z,2,32,true},1024);
    Memory ram(1024,0xff);HiddenRdram hidden(ram.size());
    std::vector<std::pair<unsigned,unsigned>> requests;
    auto fetch=[&](unsigned first,unsigned count){
        requests.emplace_back(first,count);
        std::vector<U32> data;
        for(unsigned i=first;i<first+count;++i){data.push_back(0x2000+i);data.push_back((0x3000+i)|((i&3)<<16));}
        return data;
    };
    owner.rendered(0,32);owner.rendered(0,32,true);
    owner.beforeRead(ram,hidden,4,1,fetch);
    check(requests.empty(),"Unrelated read synchronized GPU data");
    owner.beforeRead(ram,hidden,c+7,1,fetch);
    check(requests==std::vector<std::pair<unsigned,unsigned>>{{3,1}}&&ram[c+6]==0x20&&ram[c+7]==3&&hidden.get(c+6)==3,
          "Unaligned read did not synchronize only the touched color word and hidden bits");
    owner.beforeRead(ram,hidden,c+7,1,fetch);
    check(requests.size()==1,"Repeated read re-copied exact data");
    owner.beforeRead(ram,hidden,z+6,4,fetch);
    check(requests.back()==std::make_pair(3u,2u)&&ram[z+6]==0x30&&ram[z+7]==3&&ram[z+9]==4,
          "Depth DMA synchronized wrong data");
    owner.beforeWrite(ram,hidden,c+8,2,fetch);
    check(requests.back()==std::make_pair(4u,1u)&&hidden.get(c+8)==0&&!owner.gpuReadable(),
          "CPU store failed to preserve hidden bits or invalidate GPU color");
    owner.uploaded(4,1);check(owner.gpuReadable(),"Upload didn't revalidate written word");
    owner.beforeWrite(ram,hidden,z,64,fetch,true);
    check(requests.size()==3&&!owner.gpuReadable(true),"Full depth clear caused a readback or left old bits resident");
    owner.beforeWrite(ram,hidden,c+13,1,fetch,true);
    check(requests.back()==std::make_pair(6u,1u)&&ram[c+12]==0x20,
          "Partial GPU word was overwritten without preserving untouched byte");
    owner.beforeRead(ram,hidden,c+12,2,fetch);
    check(requests.size()==4,"A CPU-written pixel was copied back from stale GPU data");
    bool blocked=false;try{owner.rendered(6,1);}catch(const std::runtime_error&){blocked=true;}
    check(blocked,"Stale CPU word was permitted to blend on GPU");owner.uploaded(6,1);
    check(owner.gpuReadable()&&owner.stats().transfers==4,"Unexpected native range transfer count");
    ResidentMemory sparse({c,z,2,32,true},1024);
    requests.clear();
    sparse.rendered(2,1);sparse.rendered(7,1);sparse.rendered(9,1);
    sparse.beforeWrite(ram,hidden,c+10,2,fetch,true); // Word 5 is newer in RAM.
    ram[c+10]=0x12;ram[c+11]=0x34;hidden.set(c+10,3);
    sparse.beforeRead(ram,hidden,c+4,16,fetch);
    check(requests==std::vector<std::pair<unsigned,unsigned>>{{2,8}}&&
          ram[c+5]==2&&ram[c+15]==7&&ram[c+19]==9&&
          ram[c+10]==0x12&&ram[c+11]==0x34&&hidden.get(c+10)==3&&!sparse.gpuReadable(),
          "Grouped range read missed dirty words or overwrote a newer CPU word");
    // Adjacent DMA reads amortize a single fence and preserve CPU edits.
    ResidentMemory ahead({c,z,2,32,true,32,8},1024);
    requests.clear();ahead.rendered(0,32);ahead.rendered(0,32,true);
    ahead.beforeRead(ram,hidden,c+2,2,fetch);
    ahead.beforeRead(ram,hidden,c+4,2,fetch);
    check(requests==std::vector<std::pair<unsigned,unsigned>>{{0,8}},"Read-ahead repeated the GPU map");
    ResidentMemory shared({0x300,z,2,32,true},1024);
    shared.takeDepthFrom(ahead);requests.clear();
    ahead.beforeRead(ram,hidden,z,2,fetch);
    check(requests.empty(),"Old depth owner still synchronized stale Z");
    shared.beforeRead(ram,hidden,z,2,fetch);
    check(requests==std::vector<std::pair<unsigned,unsigned>>{{0,1}},"Shared depth ownership was not transferred");
    bool aliases=false;try{ResidentMemory broken({c,c+2,2,32,true},1024);}
    catch(const std::runtime_error&){aliases=true;}
    check(aliases,"Overlapping color and depth accepted");
    std::cout<<"PASS: only intersecting RDRAM pixels copied, hidden bits preserved, writes invalidate, complete clear skips copy\n";
}
