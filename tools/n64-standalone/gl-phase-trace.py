from pathlib import Path
import sys
src=Path(sys.argv[1])/'src'
(src/'RgdsPhaseTrace.h').write_text(r'''#pragma once
#include <chrono>
#include <cstdio>
#include <cstdlib>
namespace rgdsPhase {
using Clock=std::chrono::steady_clock;
inline bool enabled(){
    static const bool on=[] {const char* p=std::getenv("AZEEZ_N64_FRAME_STATS");return p && p[0]=='1' && p[1]=='\0';}();
    return on;
}
struct Counter {Clock::time_point last{};unsigned count=0;double sum=0,peak=0;};
struct Sample {
    Counter& c;
    const char* name;
    Clock::time_point start;
    Sample(Counter& c,const char* n):c(c),name(n),start(enabled()?Clock::now():Clock::time_point{}){}
    ~Sample(){
        if(!enabled())return;
        const auto end=Clock::now();
        using Ms=std::chrono::duration<double,std::milli>;
        if(c.last==Clock::time_point{})c.last=start;
        const double use=Ms(end-start).count(),window=Ms(end-c.last).count();
        ++c.count;c.sum+=use;if(use>c.peak)c.peak=use;
        if(window>=5000){
            std::fprintf(stderr,"AZN64 phase %s: %u calls, %.3f ms mean, %.3f ms max, %.1f ms/sec\n",name,c.count,c.sum/c.count,c.peak,c.sum*1000/window);
            c=Counter{};c.last=end;
        }
    }
};
}
#define RGDS_SAMPLE(n) static thread_local rgdsPhase::Counter rgdsCounter; const rgdsPhase::Sample rgdsSample(rgdsCounter,n)
''')
def change(name,header,a,b):
    p=src/name
    s=p.read_text()
    assert s.count(a)==1,(name,a)
    p.write_text(f'#include "{header}"\n'+s.replace(a,b))
change('DisplayWindow.cpp','RgdsPhaseTrace.h','\t_swapBuffers();','\t{ RGDS_SAMPLE("swap"); _swapBuffers(); }')
change('common/CommonAPIImpl_common.cpp','../RgdsPhaseTrace.h','void PluginAPI::ProcessDList()\n{','void PluginAPI::ProcessDList()\n{\n\tRGDS_SAMPLE("HLE display-list incl nested costs");')
change('BufferCopy/ColorBufferToRDRAM.cpp','../RgdsPhaseTrace.h','\tframeBufferList().setCurrentDrawBuffer();\n\tif (pPixels == nullptr)\n\t\treturn;','\tframeBufferList().setCurrentDrawBuffer();\n\tif (pPixels == nullptr)\n\t\treturn;\n\tRGDS_SAMPLE("RDRAM pack/snapshot");')
