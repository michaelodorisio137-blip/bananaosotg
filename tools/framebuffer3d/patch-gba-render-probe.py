#!/usr/bin/env python3
"""Apply strictly after shipped polygon trace and after standalone frontend copy."""
import pathlib,sys,shutil
root=pathlib.Path(sys.argv[1])
def rep(path,old,new):
    p=root/path;s=p.read_text();assert s.count(old)==1,(path,old,s.count(old));p.write_text(s.replace(old,new,1))
shutil.copyfile(pathlib.Path(__file__).with_name("gba-render-probe.h"),root/"gba-render-probe.h")
rep("src/gba/memory.c","static void GBASetActiveRegion(struct ARMCore* cpu, uint32_t address) {",
'''void (*azRendererBranchHook)(struct ARMCore*,uint32_t);
static void GBASetActiveRegion(struct ARMCore* cpu, uint32_t address) {
    if(azRendererBranchHook && (address>>24)==3)azRendererBranchHook(cpu,address);''')
rep("src/gba/bios.c","static void _unLz77(struct GBA* gba, int width) {",
'''void (*azRendererLzHook)(struct GBA*,uint32_t,uint32_t,unsigned);
static void _unLz77(struct GBA* gba, int width) {''')
rep("src/gba/bios.c","\tint remaining = (cpu->memory.load32(cpu, source, &cycles) & 0xFFFFFF00) >> 8;",
'''\tint remaining = (cpu->memory.load32(cpu, source, &cycles) & 0xFFFFFF00) >> 8;
    const unsigned mpOriginalLength=remaining;''')
rep("src/gba/bios.c","\tcpu->memory.accessSource = oldAccess;\n\tcpu->gprs[0] = source;\n\tcpu->gprs[1] = dest;\n\tcpu->gprs[3] = 0;",
'''    if(azRendererLzHook&&dest-cpu->gprs[1]==mpOriginalLength)
        azRendererLzHook(gba,cpu->gprs[0],cpu->gprs[1],mpOriginalLength);
\tcpu->memory.accessSource = oldAccess;
\tcpu->gprs[0] = source;
\tcpu->gprs[1] = dest;
\tcpu->gprs[3] = 0;''')
rep("src/gba/dma.c","uint16_t GBADMAWriteCNT_HI(struct GBA* gba, int dma, uint16_t control) {",
'''void (*azRendererDmaHook)(struct GBA*,unsigned,unsigned,unsigned);
uint16_t GBADMAWriteCNT_HI(struct GBA* gba, int dma, uint16_t control) {''')
rep("src/gba/dma.c","\t\tGBADMAReload(gba, dma);","\t\tGBADMAReload(gba, dma);\n        if(azRendererDmaHook)azRendererDmaHook(gba,currentDma->nextDest,width,currentDma->count);")
# Block stores after address normalization, one aggregate callback for STM.
rep("src/gba/memory.c","\tcase GBA_REGION_VRAM:\n\t\tSTM_LOOP(STORE_VRAM);",'''\tcase GBA_REGION_VRAM:
        if(azPolygonStoreHook&&cycleCounter&&mask)azPolygonStoreHook(cpu,address,4*popcount32(mask));
\t\tSTM_LOOP(STORE_VRAM);''')
# Frontend include after common trace header, must be present.
p="t2mgba.c"
rep(p,'#include "az-polygon-trace.h"','#include "az-polygon-trace.h"\n#include "gba-render-probe.h"')
rep(p,"core=c;azTraceStart();","core=c;azTraceStart();mp_start(c,NULL);")
rep(p,"azDkcCapture(c);azTraceTick();","azDkcCapture(c);azTraceTick();mp_tick(c);")
rep(p,"azTraceStop();core=NULL;","mp_stop();azTraceStop();core=NULL;")
rep(p,"int main(int argc,char** argv){",'''static int mp_fixture_test(const char* path,const char* output){
    struct mCore* c=GBACoreCreate();
    if(!c||!c->init(c))return 1;
    mCoreInitConfig(c,"mikeos-render-probe-test");
    struct mCoreOptions opts={0};opts.skipBios=true;opts.useBios=false;
    mCoreConfigLoadDefaults(&c->config,&opts);
    mCoreConfigSetIntValue(&c->config,"hwaccelVideo",0);
    mCoreConfigSetIntValue(&c->config,"threadedVideo",0);
    mCoreLoadForeignConfig(c,&c->config);
    struct VFile* f=VFileOpen(path,O_RDONLY);if(!f||!c->loadROM(c,f))return 1;
    azGbaSoftwareEnable(1,0);c->setVideoBuffer(c,software_lcd,240);c->reset(c);
    mp_start(c,output);
    for(int i=0;i<4;i++){c->runFrame(c);mp_tick(c);}
    int ok=mp.enabled&&mp.overlay_count==1&&mp_overlay[0].pc&&mp_site[0].calls;
    mp_stop();c->unloadROM(c);mCoreConfigDeinit(&c->config);c->deinit(c);
    return !ok;
}
int main(int argc,char** argv){
    if(argc==4&&!strcmp(argv[1],"--render-probe-selftest"))return mp_fixture_test(argv[2],argv[3]);''')
print("Scoped numeric renderer probe applied to mGBA core and standalone frontend")
