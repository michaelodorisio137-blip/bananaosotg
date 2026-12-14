// SPDX-License-Identifier: MPL-2.0
#include "compute.h"
#include "gba-spv.h"
#include <memory>
#include <cstdio>
#include <cstring>
extern "C" int azgba_render(const uint32_t* raw,const uint32_t* pal,const uint32_t* rows,uint32_t* output,int host_test){
    static std::unique_ptr<azvk::Compute> gpu;
    static bool failed=false;
    if(failed)return 0;
    try {
        if(!gpu){gpu=std::make_unique<azvk::Compute>();gpu->init(host_test!=0);}
        gpu->begin();
        gpu->upload(0,240*160*4,raw);gpu->upload(1,256*160*4,pal);gpu->upload(2,160*4*4,rows);gpu->upload(3,240*160*4,nullptr);
        for(unsigned i=0;i<4;i++)gpu->bind(i,i);
        gpu->dispatch(0,gba_spv,sizeof(gba_spv),15,20,1,{0,0,0,0});gpu->submit();
        std::memcpy(output,gpu->finish(3,240*160*4),240*160*4);return 1;
    } catch(const std::exception& e){std::fprintf(stderr,"[az-gba-vulkan] %s; CPU retained\n",e.what());failed=true;return 0;}
}
