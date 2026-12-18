#include "presentation_latch.hpp"
#include <cassert>
#include <iostream>
int main(){
    using fresh64::presentation::Latch;
    Latch l;
    assert(!l.current()&&!l.source()&&!l.sourceWidth());
    std::vector<std::uint8_t> frame(320*240*3);
    for(unsigned y=0;y<240;++y)for(unsigned x=0;x<320;++x){
        const auto i=3*(y*320+x);
        frame[i]=std::uint8_t(x);frame[i+1]=std::uint8_t(y);frame[i+2]=std::uint8_t((x+y)^0x55);
    }
    assert(!l.submit(frame,320,240,false));assert(!l.current());
    assert(l.submit(frame,320,240,true));assert(l.generation()==1);
    assert(l.sourceWidth()==320&&*l.source()==frame);
    const auto committed=*l.current();
    for(unsigned y=0;y<480;++y)for(unsigned x=0;x<640;++x)
        for(unsigned c=0;c<3;++c)assert(committed[3*(640*y+x)+c]==frame[3*(320*(y/2)+x/2)+c]);
    // Simulated boot handoff and partial/undersize images cannot replace it.
    assert(!l.submit({},0,0,false));assert(!l.submit(std::vector<std::uint8_t>(256*224*3),256,224,true));
    assert(!l.submit(std::vector<std::uint8_t>(640*480*3),640,480,false));
    assert(*l.current()==committed&&l.generation()==1);
    auto native=committed;native.front()^=255;native.back()^=255;
    assert(l.submit(native,640,480,true));assert(*l.current()==native&&l.generation()==2);
    assert(l.sourceWidth()==640&&l.current()==l.source());
    frame[0]=77;assert(l.submit(frame,320,240,true));frame[0]=6;
    assert(l.sourceWidth()==320&&l.source()->front()==77&&l.current()->front()==77);
    // Do not censor intentional guest black.
    native.assign(native.size(),0);assert(l.submit(native,640,480,true));assert(*l.current()==native);
    std::cout<<"PASS: exact full-canvas 2x, native 480 lines, and no fabricated transition frame\n";
}
