#!/usr/bin/env python3
from pathlib import Path
import sys
p=Path(sys.argv[1])/"src/kms.c"
s=p.read_text()
anchor="static void on_flip(int fd, unsigned seq, unsigned sec, unsigned usec, void* data)"
code=r"""
/* Sample already mapped producer buffers only while bottom UI requests it.
 * 40x30 at 5Hz; atomic publication to tmpfs, no full-frame copy or GPU readback.
 * Use the CPU source even when a GPU shader is selected to avoid waiting on GPU.
 */
static void az_reflect_publish(void)
{
    static double next;
    double now=bf_now_ms();
    if(now<next)return;
    next=now+200;
    if(!K.leased || K.shown<0)return;
    const buf_t* b=&K.b[K.shown];
    if(!b->map || !b->w || !b->h || (b->fmt!=DRM_FORMAT_RGB565 && b->fmt!=DRM_FORMAT_XRGB8888))return;
    if(access("/run/banana/az-observe-request",F_OK)==0){
        static uint8_t rgb[320*240*3];
        for(unsigned y=0;y<240;y++)for(unsigned x=0;x<320;x++){
            unsigned sx=(2*x+1)*b->w/640, sy=(2*y+1)*b->h/480;
            const uint8_t* row=(const uint8_t*)b->map+(size_t)sy*b->pitch;
            unsigned r,g,bl;
            if(b->fmt==DRM_FORMAT_RGB565){unsigned p=((const uint16_t*)row)[sx];r=(p>>11)*255/31;g=((p>>5)&63)*255/63;bl=(p&31)*255/31;}
            else {uint32_t p=((const uint32_t*)row)[sx];r=(p>>16)&255;g=(p>>8)&255;bl=p&255;}
            size_t k=(y*320+x)*3;rgb[k]=r;rgb[k+1]=g;rgb[k+2]=bl;
        }
        FILE* shot=fopen("/run/banana/az-observe-frame.tmp","wb");
        if(shot){size_t n=fwrite(rgb,1,sizeof rgb,shot);int rc=fclose(shot);
            if(n==sizeof rgb && !rc && access("/run/banana/az-observe-request",F_OK)==0 && !rename("/run/banana/az-observe-frame.tmp","/run/banana/az-observe-frame"))unlink("/run/banana/az-observe-request");
            else unlink("/run/banana/az-observe-frame.tmp");
        }
    }
    if(access("/run/banana/az-reflect-request",F_OK)!=0)return;
    uint32_t out[40*30];
    for(unsigned y=0;y<30;y++)for(unsigned x=0;x<40;x++){
        unsigned sx=(2*x+1)*b->w/80, sy=(59-2*y)*b->h/60;
        const uint8_t* row=(const uint8_t*)b->map+(size_t)sy*b->pitch;
        uint32_t v;
        if(b->fmt==DRM_FORMAT_RGB565){
            unsigned p=((const uint16_t*)row)[sx],r=p>>11,g=(p>>5)&63,bl=p&31;
            v=(r*255/31)<<16|(g*255/63)<<8|(bl*255/31);
        }else v=((const uint32_t*)row)[sx];
        out[y*40+x]=0xff000000u|v;
    }
    FILE* f=fopen("/run/banana/az-reflect-frame.tmp","wb");
    if(!f)return;
    size_t n=fwrite(out,1,sizeof out,f);
    int rc=fclose(f);
    if(n==sizeof out && rc==0)rename("/run/banana/az-reflect-frame.tmp","/run/banana/az-reflect-frame");
}
"""
assert s.count(anchor)==1
s=s.replace(anchor,code+"\n"+anchor,1)
anchor="    K.last_flip = bf_now_ms();"
assert s.count(anchor)==1
s=s.replace(anchor,anchor+"\n    az_reflect_publish();",1)
p.write_text(s)

# NES quick settings: use the same FCEUmm palette option as RetroArch.
# Save only the selected palette in BananaFront's own data directory.
root = Path(sys.argv[1])
(root / "src/azeez_nes_palette.h").write_text("/* Native FCEUmm palettes; no shader or viewport changes. */\n#pragma once\n#include <stdio.h>\n#include <stdlib.h>\n#include <string.h>\n#include <unistd.h>\n#include \"bf.h\"\nstatic const struct { const char* key; const char* label; } az_nes_palettes[] = {\n    { \"default\", \"Default\" },\n    { \"asqrealc\", \"ASQ Real\" },\n    { \"restored-wii-vc\", \"Restored Wii VC\" },\n    { \"wii-vc\", \"Wii Virtual Console\" },\n    { \"rgb\", \"Nintendo RGB\" },\n    { \"yuv-v3\", \"YUV-V3\" },\n    { \"unsaturated-final\", \"Unsaturated Final\" },\n    { \"sony-cxa2025as-us\", \"Sony CXA2025AS\" },\n    { \"pal\", \"PAL\" },\n    { \"bmf-final2\", \"BMF Final 2\" },\n    { \"bmf-final3\", \"BMF Final 3\" },\n    { \"smooth-fbx\", \"Smooth FBX\" },\n    { \"composite-direct-fbx\", \"Composite Direct\" },\n    { \"pvm-style-d93-fbx\", \"PVM Style D93\" },\n    { \"ntsc-hardware-fbx\", \"NTSC Hardware\" },\n    { \"nes-classic-fbx-fs\", \"NES Classic Fixed\" },\n    { \"nescap\", \"NESCAP\" },\n    { \"wavebeam\", \"Wavebeam\" },\n    { \"digital-prime-fbx\", \"Digital Prime\" },\n    { \"magnum-fbx\", \"Magnum\" },\n    { \"smooth-v2-fbx\", \"Smooth V2\" },\n    { \"nes-classic-fbx\", \"NES Classic\" },\n    { \"royaltea\", \"Royaltea PVM\" },\n    { \"mugicha\", \"Mugicha\" },\n    { \"custom\", \"Custom (file)\" },\n    { \"raw\", \"Raw (decoder)\" },\n};\n#define AZ_NES_PALETTE_COUNT ((int)(sizeof az_nes_palettes / sizeof az_nes_palettes[0]))\nstatic inline int az_nes_palette_index(const char* value)\n{\n    if (value) for (int i = 0; i < AZ_NES_PALETTE_COUNT; ++i)\n        if (!strcmp(value, az_nes_palettes[i].key)) return i;\n    return -1;\n}\nstatic inline bool az_nes_palette_path(char* out, size_t n)\n{\n    int len = snprintf(out, n, \"%s/nes-palette.conf\", bf_data_dir());\n    return len >= 0 && (size_t)len < n;\n}\nstatic inline bool az_nes_palette_store(const char* value)\n{\n    char path[1600], tmp[1620];\n    if (az_nes_palette_index(value) < 0 || !bf_mkdirs(bf_data_dir()) ||\n        !az_nes_palette_path(path, sizeof path)) return false;\n    int len = snprintf(tmp, sizeof tmp, \"%s.XXXXXX\", path);\n    if (len < 0 || (size_t)len >= sizeof tmp) return false;\n    int fd = mkstemp(tmp);\n    if (fd < 0) return false;\n    FILE* f = fdopen(fd, \"w\");\n    if (!f) { close(fd); unlink(tmp); return false; }\n    bool ok = fprintf(f, \"fceumm_palette = \\\"%s\\\"\\n\", value) > 0;\n    if (fclose(f) != 0) ok = false;\n    if (ok && rename(tmp, path) == 0) return true;\n    unlink(tmp);\n    return false;\n}\n")
for rel, old, new in [["src/menu_host.c","#include \"bf.h\"","#include \"bf.h\"\n#include \"azeez_nes_palette.h\""],["src/menu_host.c","static int opt_count(void* ctx) { (void)ctx; return 2; }","static int opt_count(void* ctx) { (void)ctx; return bf_core_option(\"fceumm_palette\") ? 3 : 2; }"],["src/menu_host.c","return i == 0 ? \"Shader\" : \"Picture size\";","return i == 2 ? \"NES palette\" : i == 0 ? \"Shader\" : \"Picture size\";"],["src/menu_host.c","return i == 0 ? 4 : 3;","return i == 2 ? AZ_NES_PALETTE_COUNT : i == 0 ? 4 : 3;"],["src/menu_host.c","return i == 0 ? SH_LABEL[v & 3] : SC_LABEL[v % 3];","return i == 2 ? az_nes_palettes[v >= 0 && v < AZ_NES_PALETTE_COUNT ? v : 0].label : i == 0 ? SH_LABEL[v & 3] : SC_LABEL[v % 3];"],["src/menu_host.c","    if (i == 1) return (int)bf_video_get_scale();","    if (i == 2) {\n        int n = az_nes_palette_index(bf_core_option(\"fceumm_palette\"));\n        return n < 0 ? 0 : n;\n    }\n    if (i == 1) return (int)bf_video_get_scale();"],["src/menu_host.c","    if (i == 1) {\n        bf_video_set_scale","    if (i == 2) {\n        if (v < 0 || v >= AZ_NES_PALETTE_COUNT) return;\n        const char* value = az_nes_palettes[v].key;\n        bf_core_option_set(\"fceumm_palette\", value);\n        if (!az_nes_palette_store(value)) bf_log(\"menu: could not save NES palette\");\n        return;\n    }\n    if (i == 1) {\n        bf_video_set_scale"],["src/core.c","#include \"bf.h\"","#include \"bf.h\"\n#include \"azeez_nes_palette.h\""],["src/core.c","    // BananaFront's own overrides (e.g. a stress test's), never RetroArch's files","    // The explicit BananaFront NES palette selection is separate from RetroArch's files.\n    if (opt_find(\"fceumm_palette\")) {\n        char saved[64], file[1600];\n        if (az_nes_palette_path(file, sizeof file) &&\n            bf_conf_file_get(file, \"fceumm_palette\", saved, sizeof saved) &&\n            az_nes_palette_index(saved) >= 0)\n            bf_conf_set(&c, \"fceumm_palette\", saved);\n    }\n    // BananaFront's own overrides (e.g. a stress test's), never RetroArch's files"]]:
    p = root / rel
    s = p.read_text()
    if new in s:
        continue
    if s.count(old) != 1:
        raise SystemExit("NES palette patch anchor mismatch: " + rel + ": " + old)
    p.write_text(s.replace(old, new, 1))
print("NES quick settings: 24 native palettes plus custom and raw; persistent selection")

# The pinned BananaFront core exports these functions but bf.h omits them.
p = root / "src/bf.h"
s = p.read_text()
anchor = "void bf_core_options_load(const char* config_dir, const char* game);"
declarations = "\nconst char* bf_core_option(const char* key);\nvoid bf_core_option_set(const char* key, const char* val);"
if declarations not in s:
    assert s.count(anchor) == 1
    p.write_text(s.replace(anchor, anchor + declarations, 1))
