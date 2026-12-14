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
# Actual renderer-side expansion is an isolated shadow pass, not a stretched
# scanout. First supported mode is progressive 2x with one initialized display
# buffer, no texture feedback. Retain original RDP for game-visible state.
shutil.copyfile(Path(__file__).with_name("expand.hpp"),root/"azeez_expand.hpp")
replace('#include "azeez_viewport.hpp"','#include "azeez_viewport.hpp"\n#include "azeez_expand.hpp"'.replace('\\n','\n'))
replace('static std::unique_ptr<RDP::CommandProcessor> processor;', '''static std::unique_ptr<RDP::CommandProcessor> processor;
static std::unique_ptr<RDP::CommandProcessor> azshadow;
static std::vector<azn64::Words> azcommands;
static bool azoverflow=false;
static bool azshadow_failed=false;
static unsigned azcolor_type=2;
static bool azexpanded=false;
static void azcapture(const uint32_t *words,unsigned n) {
    if(azoverflow)return;
    if(azcommands.size()>=65536){azoverflow=true;azcommands.clear();return;}
    azcommands.emplace_back(words,words+n);
}
static Vulkan::ImageHandle azrender_expanded(Vulkan::Device &device,const RDP::ScanoutOptions &base) {
    const azn64::VI vi{*gfx.VI_STATUS_REG,*gfx.VI_ORIGIN_REG,*gfx.VI_WIDTH_REG,
        *gfx.VI_H_START_REG,*gfx.VI_V_START_REG,*gfx.VI_X_SCALE_REG,
        *gfx.VI_Y_SCALE_REG,*gfx.VI_V_SYNC_REG};
    const auto g=azn64::classify(vi);
    const auto c=azn64::plan(g);
    auto capture=std::move(azcommands);azcommands.clear();
    const bool overflow=azoverflow;azoverflow=false;
    if(overflow||azshadow_failed||!azn64::needs_expansion(c)||c.scale!=2)return {};
    // VI origin normally points at start of the framebuffer, but some titles
    // use an offset. Do not guess a target for these modes.
    const auto color=vi.origin&0xffffff;
    auto replay=azn64::expand(capture,g,color);
    if(!replay.valid)return {};
    for(const auto &w:capture)if(azn64::opcode(w)==0x3f&&(w[1]&0xffffff)==color)
        azcolor_type=(w[0]>>19)&3;
    if(!azshadow){
        azshadow.reset(new RDP::CommandProcessor(device,nullptr,0,0x800000,0x400000,0));
        if(!azshadow->device_is_supported()){azshadow.reset();azshadow_failed=true;return {};}
    }
    // All color and Z writes in the replay are to private GPU memory.
    for(const auto &w:replay.commands)azshadow->enqueue_command(unsigned(w.size()),w.data());
    // VI scanout from the expanded 320x240 logical canvas. Exact nearest 2x
    // horizontal replication at VI, exact nearest 2x vertical at presentation.
    azshadow->set_vi_register(RDP::VIRegister::Control,azcolor_type|0x300);
    azshadow->set_vi_register(RDP::VIRegister::Origin,azn64::shadow_color);
    azshadow->set_vi_register(RDP::VIRegister::Width,c.w);
    azshadow->set_vi_register(RDP::VIRegister::HStart,(108u<<16)|748u);
    azshadow->set_vi_register(RDP::VIRegister::VStart,(34u<<16)|514u);
    azshadow->set_vi_register(RDP::VIRegister::XScale,512);
    azshadow->set_vi_register(RDP::VIRegister::YScale,1024);
    azshadow->set_vi_register(RDP::VIRegister::VSync,525);
    auto options=base;
    options.vi.aa=false;options.vi.scale=false;options.vi.gamma_dither=false;
    options.vi.divot_filter=false;options.vi.dither_filter=false;
    options.upscale_deinterlacing=false;options.blend_previous_frame=false;
    options.persist_frame_on_invalid_input=false;options.downscale_steps=0;
    options.crop_rect.enable=false;options.crop_overscan_pixels=0;
    auto image=azshadow->scanout(options);
    if(image&&image->get_width()==640&&image->get_height()==240){
        static bool announced=false;
        if(!announced){std::fprintf(stderr,"AZN64: real expanded RDP replay active\\n");announced=true;}
        azexpanded=true;
        return image;
    }
    return {};
}'''.replace('active\\n','active\\\\n'))
replace('Vulkan::ImageHandle image = processor->scanout(opts);','''Vulkan::ImageHandle image = processor->scanout(opts);
    azexpanded=false;
    if(auto expanded=azrender_expanded(device,opts))image=std::move(expanded);''')
replace('calculate_viewport(&vp.x, &vp.y, &vp.width, &vp.height);','''if(azexpanded) {
                // No aspect correction: the private VI output is 640x240 and
                // each original scanline occupies precisely two panel rows.
                vp.x=0;vp.y=0;vp.width=640;vp.height=480;
            } else calculate_viewport(&vp.x, &vp.y, &vp.width, &vp.height);''')
replace('if (command >= 8)\n\t\t\tprocessor->enqueue_command(cmd_length * 2, &cmd_data[2 * cmd_cur]);','''if (command >= 8) {
            azcapture(&cmd_data[2 * cmd_cur],cmd_length * 2);
            processor->enqueue_command(cmd_length * 2, &cmd_data[2 * cmd_cur]);
        }''')
replace('processor.reset();\n\twsi.reset();','azshadow.reset();\n\tazcommands.clear();azoverflow=false;azshadow_failed=false;azexpanded=false;\n\tprocessor.reset();\n\twsi.reset();')
p.write_text(s)
print("PASS: live ROM and VI probe attached to native Vulkan RDP; GPU fallback rejected")
