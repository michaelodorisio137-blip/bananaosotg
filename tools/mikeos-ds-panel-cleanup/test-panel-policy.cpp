#include "AzPanelPolicy.h"
#include <cassert>
#include <vector>
#include <cstdio>
struct BG {unsigned Num,DispCnt; unsigned BGCnt[4];};
int main(){
 BG title{0,0x213f10,{0x0800,0x0989,0x0a92,0x0b93}};
 assert(azpanel::select("ASPE",0,title).mask==12);
 assert(!azpanel::select("ASPE",1,title).active);
 assert(!azpanel::select("ABCD",0,title).active);
 BG files{0,0x213f10,{0x0086,0x0184,0x0385,0x0493}};
 auto file=azpanel::select("ASPE",0,files);
 assert(!file.permits(2,-1,60)&&file.permits(2,-1,130));
 assert(!file.permits(0,-1,130)&&file.permits(2,10,60));
 BG master{1,0xdcc0111f,{0x4087,0x4290,0x4492,0x0691}};
 assert(azpanel::select("AWAE",0,master).matte);
 BG city{1,0x111310,{0x480a,0x0f00,0x0e18,0x0d0b}};
 assert(azpanel::select("AZWE",0,city).city);
 city.BGCnt[0]++;
 assert(!azpanel::select("AZWE",0,city).active);
 std::vector<uint32_t> image(256*192,0xff9c4831);
 assert(azpanel::perimeterColor(image.data(),1)==0xff9c4831);
 puts("PASS revision and scene guards, file/flower split, static matte and city route");
}
