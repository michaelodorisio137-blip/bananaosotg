#include "rdp_compute.hpp"
#include <iostream>
using namespace fresh64::rdp;
static void require(bool b,const char* why){if(!b)throw std::runtime_error(why);}
static void test(unsigned format,bool threaded){
    setenv("MICHAEL64_CART_RESIDENT","1",1);
    ComputeRdp gl;require(gl.start("gles"),"Need GLES");
    if(threaded)gl.enableWorker();
    Pipeline cpu,gpu;Memory a(2<<20,0xff),b;
    cpu.color={0,format,320,0x1000};cpu.zBase=0x90000;cpu.zSet=true;
    cpu.scissor={0,0,320,240};cpu.expanded.begin(cpu.color.base,320,240,false,format);
    // An open, complete, black clear with full field metadata.
    for(int y=0;y<240;++y)for(int x=0;x<320;++x)
        cpu.expanded.draw(x,y,{0,0,0,255},false,false,0,false,0,format==2,true);
    if(threaded){cpu.expanded.seal(7);cpu.expanded.markPresented(7);}
    gpu=cpu;b=a;
    const U64 rect[]={U64(0x244fc3bc)<<32,0};
    for(unsigned i=0;i<7;++i){
        for(auto* r:{&cpu,&gpu}){
            r->primitive=0x305070ffu+i*0x03020100u;
            r->primitiveDepth=18000-i*300;
            r->modes=0x34;
            r->combineSet=true;r->combine=(U64(3)<<6)|3;
        }
        cpu.execute(a,0x24,rect);
        require(gl.submit(gpu,b,0x24,rect),"Cartridge batch not submitted");
    }
    if(threaded)require(gl.queueFrame(gpu,b,1),"Could not queue cartridge resolve");
    gl.flush(gpu,b);
    if(threaded)cpu.expanded.seal(1);
    require(gl.cartridgeGpuBatches()==1,"Dual-plane GPU resolve did not execute");
    require(a==b,"Native color or depth mismatch");
    const auto& l=cpu.expanded;const auto& r=gpu.expanded;
    require(l.rgb==r.rgb&&l.coverage==r.coverage&&l.depth==r.depth&&l.covered==r.covered&&
            l.onlyClear==r.onlyClear&&l.fieldMask==r.fieldMask&&l.readyRgb==r.readyRgb,"Expanded lifecycle mismatch");
    if(format==2)for(unsigned i=cpu.color.base;i<cpu.color.base+320*240*2;i+=2)
        require(cpu.hidden.get(i)==gpu.hidden.get(i),"Hidden coverage mismatch");
    require(gl.metrics().readback==0,"Fragment buffer read back");
    gl.report();
}
int main(){
    test(2,false);test(3,true);
    std::cout<<"PASS: one shader output resolves native and expanded cartridge planes without per-fragment readback\n";
}
