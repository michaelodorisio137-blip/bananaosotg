#include <cstdint>
#include <array>
#include <cstdio>
extern "C" int azgba_render(const uint32_t*,const uint32_t*,const uint32_t*,uint32_t*,int);
int main(){
    static std::array<uint32_t,240*160> raw{},out{};
    static std::array<uint32_t,256*160> pal{};
    static std::array<uint32_t,160*4> rows{};
    for(unsigned y=0;y<160;y++){
        unsigned mode=3+y%3,w=mode==5?160:240;
        if(mode==5&&y>=128)w=0;
        rows[y*4]=mode;rows[y*4+1]=w;
        for(unsigned x=0;x<256;x++)pal[y*256+x]=(x*137+y*31)&32767;
        for(unsigned x=0;x<240;x++)raw[y*240+x]=(x*71+y*13)&32767;
    }
    if(!azgba_render(raw.data(),pal.data(),rows.data(),out.data(),1))return 1;
    for(unsigned y=0;y<160;y++)for(unsigned x=0;x<240;x++){
        unsigned expected=x>=rows[y*4+1]?pal[y*256]:rows[y*4]==4?pal[y*256+(raw[y*240+x]&255)]:raw[y*240+x];
        if(out[y*240+x]!=expected){std::fprintf(stderr,"GBA raster mismatch %u %u\n",x,y);return 2;}
    }
    std::puts("PASS: 38400 exact native Vulkan mode 3/4/5 bitmap pixels");
}
