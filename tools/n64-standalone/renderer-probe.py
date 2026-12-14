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
          azn64::needs_expansion(c)?"EXPANSION_REQUIRED":c.valid?"not_required":"unverified");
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
(root/"azeez_expand.hpp").write_text(Path(__file__).with_name("expand.hpp").read_text().replace('"viewport.hpp"','"azeez_viewport.hpp"'))
replace('#include "azeez_viewport.hpp"','#include "azeez_viewport.hpp"\n#include "azeez_expand.hpp"'.replace('\\n','\n'))
replace('static std::unique_ptr<RDP::CommandProcessor> processor;', '''static std::unique_ptr<RDP::CommandProcessor> processor;
static std::unique_ptr<RDP::CommandProcessor> azshadow;
static std::vector<azn64::Words> azcommands;
static bool azoverflow=false;
static bool azshadow_failed=false;
static unsigned azcolor_type=2;
int az_output_lines=240;
extern uint32_t rdram_size;
static azn64::Words aztexture_image;
static std::vector<azn64::TextureLoad> aztextures;
static std::vector<uint32_t> azseen_targets;
static size_t aztexture_bytes=0;
static bool aztextures_bad=false;
static unsigned azshadow_factor=0;
static bool azexpanded=false;
static void azcapture(const uint32_t *words,unsigned n) {
    if(azoverflow)return;
    if(azcommands.size()>=65536){azoverflow=true;azcommands.clear();return;}
    azcommands.emplace_back(words,words+n);
    const auto &w=azcommands.back();
    const unsigned op=azn64::opcode(w);
    if(op==0x3f||op==0x3e){
        const auto addr=w[1]&0xffffff;
        if(std::find(azseen_targets.begin(),azseen_targets.end(),addr)==azseen_targets.end()){
            if(azseen_targets.size()==128)azseen_targets.erase(azseen_targets.begin());
            azseen_targets.push_back(addr);
        }
    }
    if(op==0x3d)aztexture_image=w;
    if((op==0x30||op==0x33||op==0x34)&&!aztextures_bad){
        azn64::TextureLoad t;
        if(!azn64::capture_texture(aztexture_image,w,gfx.RDRAM,rdram_size,t)||
           aztexture_bytes+t.bytes.size()>0x500000u){aztextures_bad=true;return;}
        aztexture_bytes+=t.bytes.size();
        aztextures.push_back(std::move(t));
    }
}
static Vulkan::ImageHandle azrender_expanded(Vulkan::Device &device) {
    const azn64::VI vi{*gfx.VI_STATUS_REG,*gfx.VI_ORIGIN_REG,*gfx.VI_WIDTH_REG,
        *gfx.VI_H_START_REG,*gfx.VI_V_START_REG,*gfx.VI_X_SCALE_REG,
        *gfx.VI_Y_SCALE_REG,*gfx.VI_V_SYNC_REG};
    const auto g=azn64::classify(vi);
    const auto c=azn64::plan(g);
    auto capture=std::move(azcommands);azcommands.clear();
    auto textures=std::move(aztextures);aztextures.clear();aztexture_bytes=0;
    const bool overflow=azoverflow||aztextures_bad;azoverflow=false;aztextures_bad=false;
    const auto present=azn64::presentation(c,az_output_lines);
    if(!present.valid)return {};
    const unsigned factor=present.renderer_factor;
    const unsigned present_w=present.output_w,present_h=present.output_h;
    const auto color=vi.origin&0xffffff;
    // When the source already fills the selected matrix at native resolution,
    // do not replay it. Bypass analog blanking but do not synthesize lost lines.
    if(!azn64::needs_expansion(c)&&factor==1&&g.stride==g.w){
        auto image=processor->scanout_canvas(c.w,c.h,color,vi.control&3);
        if(image&&image->get_width()==present_w&&image->get_height()==present_h){azexpanded=true;return image;}
        return {};
    }
    if(overflow||azshadow_failed)return {};
    auto replay=azn64::expand(capture,g,color,&textures,&azseen_targets);
    if(!replay.valid)return {};
    for(const auto &w:capture)if(azn64::opcode(w)==0x3f&&(w[1]&0xffffff)==color)
        azcolor_type=(w[0]>>19)&3;
    if(!azshadow||azshadow_factor!=factor){
        azshadow.reset();
        azshadow.reset(new RDP::CommandProcessor(device,nullptr,0,0x800000,0x400000,
                       factor==2 ? RDP::COMMAND_PROCESSOR_FLAG_UPSCALING_2X_BIT : 0));
        if(!azshadow->device_is_supported()){azshadow.reset();azshadow_failed=true;return {};}
        azshadow_factor=factor;
    }
    if(!replay.uploads.empty()){
        // Previous texture reads finish before reusing the private upload arena.
        azshadow->idle();
        auto *ram=static_cast<uint8_t *>(azshadow->begin_write_rdram());
        if(!ram)return {};
        for(const auto &upload:replay.uploads)
            std::memcpy(ram+upload.destination,upload.load->bytes.data(),upload.load->bytes.size());
        azshadow->end_write_rdram();
    }
    for(const auto &w:replay.commands)azshadow->enqueue_command(unsigned(w.size()),w.data());
    auto image=azshadow->scanout_canvas(c.w,c.h,azn64::shadow_color,azcolor_type);
    if(image&&image->get_width()==present_w&&image->get_height()==present_h){
        static bool announced=false;
        if(!announced){std::fprintf(stderr,"AZN64: real expanded RDP replay active\\n");announced=true;}
        azexpanded=true;
        return image;
    }
    return {};
}''')
replace('Vulkan::ImageHandle image = processor->scanout(opts);','''azexpanded=false;
    Vulkan::ImageHandle image = azrender_expanded(device);
    if(!image) image=processor->scanout(opts);''')
replace('calculate_viewport(&vp.x, &vp.y, &vp.width, &vp.height);','''if(azexpanded) {
                // 320x240 -> exact 2x in both axes; 640x480 -> exact 1x.
                vp.x=0;vp.y=0;vp.width=640;vp.height=480;
            } else calculate_viewport(&vp.x, &vp.y, &vp.width, &vp.height);''')
replace('if (command >= 8)\n\t\t\tprocessor->enqueue_command(cmd_length * 2, &cmd_data[2 * cmd_cur]);','''if (command >= 8) {
            azcapture(&cmd_data[2 * cmd_cur],cmd_length * 2);
            processor->enqueue_command(cmd_length * 2, &cmd_data[2 * cmd_cur]);
        }''')
replace('processor.reset();\n\twsi.reset();','azshadow.reset();\n\tazcommands.clear();aztextures.clear();aztexture_image.clear();azseen_targets.clear();aztexture_bytes=0;aztextures_bad=false;azshadow_factor=0;azoverflow=false;azshadow_failed=false;azexpanded=false;\n\tprocessor.reset();\n\twsi.reset();')
p.write_text(s)
p=root/"gfx_m64p.cpp"
s=p.read_text()
replace('ConfigSetDefaultInt(configVideoParallel, KEY_UPSCALING,','ConfigSetDefaultInt(configVideoParallel, "OutputLines", 240, "AzeezOS output: 240 (320x240 doubled) or 480 (640x480 native)");\n    ConfigSetDefaultInt(configVideoParallel, KEY_UPSCALING,')
replace('window_width = ConfigGetParamInt(configVideoParallel, KEY_SCREEN_WIDTH);','extern int az_output_lines;\n    az_output_lines = ConfigGetParamInt(configVideoParallel, "OutputLines") == 480 ? 480 : 240;\n    window_width = 640;')
replace('window_height = ConfigGetParamInt(configVideoParallel, KEY_SCREEN_HEIGHT);','window_height = 480;')
replace('vk_rescaling = ConfigGetParamInt(configVideoParallel, KEY_UPSCALING);','vk_rescaling = 1; // game-visible RDP stays native; only the presentation RDP changes scale')
replace('window_widescreen = ConfigGetParamBool(configVideoParallel, KEY_WIDESCREEN);','window_widescreen = false;')
p.write_text(s)
print("PASS: live ROM and VI probe attached to native Vulkan RDP; GPU fallback rejected")

# Granite can request one temporary surface during GPU selection, then a
# separate real surface for the swapchain. A failed attempt must not submit
# a frame or let callbacks access an uninitialized device.
p=root/"parallel_imp.cpp"
s=p.read_text()
replace('void vk_destroy()\n{\n\tif (wsi)\n\t\twsi->end_frame();',
        'void vk_destroy()\n{')
replace('if (!screen_set_mode(window_fullscreen))\n\t\treturn false;',
        'if (!screen_set_mode(window_fullscreen)) { screen_close(); return false; }')
replace('if (!::Vulkan::Context::init_loader(nullptr))\n\t\treturn false;',
        'if (!::Vulkan::Context::init_loader(nullptr)) { screen_close(); return false; }')
replace('\twsi->begin_frame();\n\treturn true;',
        '\tif (!wsi->begin_frame()) { vk_destroy(); return false; }\n\treturn true;')
p.write_text(s)
gfx=root/"gfx_m64p.cpp"
src=gfx.read_text()
def one(a,b):
    global src
    assert src.count(a)==1,(a,src.count(a))
    src=src.replace(a,b,1)
one('        vk_destroy();\n    }\n}', '        vk_destroy();\n        vk_initialized = false;\n    }\n}')
for name in ('ShowCFB','UpdateScreen'):
    a='EXPORT void CALL '+name+'(void)\n{\n    vk_rasterize();'
    one(a,a.replace('    vk_rasterize();','    if (vk_initialized) vk_rasterize();'))
one('    if (dest)\n    {\n        vk_read_screen', '    if (dest && vk_initialized)\n    {\n        vk_read_screen')
one('    vk_resize();','    if (vk_initialized) vk_resize();')
one('EXPORT void CALL ProcessRDPList(void)\n{', 'EXPORT void CALL ProcessRDPList(void)\n{\n    if (!vk_initialized) return;')

gfx.write_text(src)
wsi=root/"vulkan/wsi.cpp"
src=wsi.read_text()
one('VkSurfaceKHR tmp_surface = platform->create_surface(new_context->get_instance(), VK_NULL_HANDLE);',
    'VkSurfaceKHR tmp_surface = platform->create_surface(new_context->get_instance(), VK_NULL_HANDLE);\n\tif (!tmp_surface) { LOGE("No Vulkan presentation surface.\\n"); return false; }')
wsi.write_text(src)
platform=root/"wsi_platform.cpp"
src=platform.read_text()
one('void MupenWSIPlatform::destroy_surface(VkInstance instance, VkSurfaceKHR surface)\n{\n}',
    'void MupenWSIPlatform::destroy_surface(VkInstance instance, VkSurfaceKHR surface)\n{\n    Vulkan::WSIPlatform::destroy_surface(instance, surface);\n}')
platform.write_text(src)
