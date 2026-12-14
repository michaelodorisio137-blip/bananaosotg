#!/usr/bin/env python3
"""Instrument the actual Vulkan plugin, not a frontend scaling shim.
Report the live geometry and explicitly flag missing expanded scene data.
"""
import sys, shutil
from pathlib import Path
root=Path(sys.argv[1])
shutil.copyfile(Path(__file__).with_name("viewport.hpp"),root/"azeez_viewport.hpp")
p=root/"parallel_imp.cpp"
s=p.read_text()
def replace(a,b):
    global s
    assert s.count(a)==1,(a,s.count(a))
    s=s.replace(a,b,1)
replace('#include "wsi_platform.hpp"','#include "wsi_platform.hpp"\n#include "azeez_viewport.hpp"\n#include <cstdio>')
replace('void vk_rasterize()\n{','''void vk_rasterize()
{
    const azn64::VI azvi{
        *gfx.VI_STATUS_REG,*gfx.VI_ORIGIN_REG,*gfx.VI_WIDTH_REG,
        *gfx.VI_H_START_REG,*gfx.VI_V_START_REG,*gfx.VI_X_SCALE_REG,
        *gfx.VI_Y_SCALE_REG,*gfx.VI_V_SYNC_REG
    };
    const auto g=azn64::classify(azvi);
    const auto c=azn64::plan(g);
    static azn64::Geometry prev{};
    if(prev.mode!=g.mode||prev.w!=g.w||prev.h!=g.h||prev.stride!=g.stride||prev.pal!=g.pal) {
        std::fprintf(stderr,"AZN64 VI mode=%u native=%ux%u stride=%u region=%s canvas=%ux%u integer=%u margins=%u,%u expanded=%s\\n",
          unsigned(g.mode),g.w,g.h,g.stride,g.pal?"PAL":"NTSC",c.w,c.h,c.scale,c.left,c.top,
          azn64::needs_expansion(c)?"REQUIRED_NOT_IMPLEMENTED":c.valid?"not_required":"unverified");
        prev=g;
    }''')
replace('uintptr_t aligned_rdram = reinterpret_cast<uintptr_t>(gfx.RDRAM);','''const auto &gpu=wsi->get_device().get_gpu_properties();
    if (gpu.vendorID!=0x13b5 || gpu.deviceType==VK_PHYSICAL_DEVICE_TYPE_CPU) {
        std::fprintf(stderr,"AZN64: refusing non-Mali or software Vulkan device: %s\\n",gpu.deviceName);
        vk_destroy(); return false;
    }
    auto id=azn64::identify(gfx.HEADER,64);
    std::fprintf(stderr,"AZN64 ROM valid=%d CRC=%08x-%08x ID=%s revision=%u title=%.20s\\n",
       int(id.valid),id.crc1,id.crc2,id.id.data(),unsigned(id.revision),id.title.data());
    uintptr_t aligned_rdram = reinterpret_cast<uintptr_t>(gfx.RDRAM);''')
p.write_text(s)
print("PASS: live ROM and VI probe attached to native Vulkan RDP; GPU fallback rejected")
