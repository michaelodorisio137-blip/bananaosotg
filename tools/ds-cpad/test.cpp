#include "az-cpad.h"
#include <cassert>
#include <vector>
#include <map>
using namespace bananads::azcpad;
struct Code { std::string Name; bool Enabled; std::vector<uint32_t> Code; };
int main() {
    const Code inactive{"CPAD",false,{address}}, wrong{"CPAD",true,{0x00123456}},
        unrelated{"Invincibility",true,{address}}, left{"CPAD",true,{address}},
        packed{"CPAD + Nub",true,{address}},
        extended{"CPAD + Nub",true,{address,address,0xE2001000,8,0xE1D100F6,0}};
    assert(detect(std::vector{inactive,wrong,unrelated})==Off);
    assert(detect(std::vector{left})==Left);
    assert(detect(std::vector{packed})==Packed);
    assert(detect(std::vector{extended})==Extended);
    assert(detect(std::vector{left,packed})==Off);
    assert(profile("left")==Left && profile("extended")==Extended && profile("random")==Off);
    assert(normalize(127,0,254)==0 && normalize(100,-100,100)==1 && normalize(0,0,0)==0);
    assert(axes(.05f,.05f).x==0 && axes(0,-1).y==105);
    assert(axes(.35f,0).x>0 && axes(.35f,0).x<axes(.65f,0).x && axes(.65f,0).x<105);
    assert(axes(1,1).x==74 && axes(1,1).y==-74);
    unsigned reads = 0;
    auto read = [&](bool right) { ++reads; return right ? Axes{-50,55} : Axes{10,20}; };
    auto got = sample(Off, true, read);
    assert(reads == 0 && got.primary.x == 0 && got.nub.x == 0);
    got = sample(Left, false, read);
    assert(reads == 1 && got.primary.x == 10 && got.nub.x == 0);
    got = sample(Left, true, read);
    assert(reads == 2 && got.primary.x == -50 && got.nub.x == 0);
    got = sample(Extended, true, read);
    assert(reads == 4 && got.primary.y == 55 && got.nub.y == 20);
    got = sample(Packed, false, read);
    assert(reads == 6 && got.primary.y == 20 && got.nub.y == 55);
    std::map<uint32_t,uint32_t> bus;
    auto wr=[&](uint32_t a,uint32_t v){bus[a]=v;};
    write(Off,{105,105},{0,0},wr,wr);
    assert(bus.empty());
    write(Packed,{-20,35},{-50,55},wr,wr);
    assert(bus.size()==2 && bus[address]==0x23ec && bus[address+4]==0x0037ce00);
    bus.clear();
    write(Extended,{10,20},{-50,55},wr,wr);
    assert(bus.size()==7 && bus[address+6]==0xffce && bus[address+8]==55);
    write(Extended,{},{},wr,wr);
    for(const auto& p:bus) assert(p.second==0);
}
