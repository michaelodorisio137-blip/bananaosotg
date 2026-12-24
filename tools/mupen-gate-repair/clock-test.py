from pathlib import Path
import subprocess, tempfile,sys
s=(Path(sys.argv[1])/'libretro/libretro.c').read_text()
a=s.index('       mikeosRequestedFullspeed=EnableFullspeed;')
b=s.index('#ifdef HAVE_THR_AL',a)
snippet=s[a:b]
src=r'''
#include <assert.h>
#include <stdint.h>
#include <string.h>
#include <stdio.h>
static uint32_t EnableFullspeed,CountPerOp,CountPerOpDenomPot,CountPerScanlineOverride,EnableFrameDuping,EnableFBEmulation;
static uint32_t mikeosRequestedFullspeed,mikeosRequestedCountPerOp,mikeosRequestedDenom,mikeosRequestedScanline;
enum { RDP_PLUGIN_GLIDEN64,RDP_PLUGIN_ANGRYLION,RDP_PLUGIN_PARALLEL };
static int current_rdp_type;
static void actual(const char*mikeos_mode,const char*mikeos_expand) {
'''+snippet+r'''
}
int main(){
 const char*modes[]={NULL,"","240p","480p","240p "};const char*flags[]={NULL,"","0","1","10"};unsigned tests=0;
 for(unsigned m=0;m<5;m++)for(unsigned f=0;f<5;f++)for(current_rdp_type=0;current_rdp_type<3;current_rdp_type++)for(unsigned stale=0;stale<2;stale++){
  EnableFullspeed=stale;CountPerOp=stale?4:0;CountPerOpDenomPot=stale?3:0;CountPerScanlineOverride=stale?2500:0;EnableFrameDuping=EnableFBEmulation=0;
  actual(modes[m],flags[f]);
  assert(mikeosRequestedFullspeed==stale && mikeosRequestedCountPerOp==(stale?4:0) && mikeosRequestedDenom==(stale?3:0) && mikeosRequestedScanline==(stale?2500:0));
  if(m==2&&f==3&&current_rdp_type==0){
   assert(EnableFullspeed==0 && CountPerOp==0 && CountPerOpDenomPot==0 && CountPerScanlineOverride==0 && EnableFrameDuping==0);
  }else{
   assert(EnableFullspeed==stale && CountPerOp==(stale?1:0) && CountPerOpDenomPot==(stale?3:0) && CountPerScanlineOverride==(stale?2500:0));
   assert(EnableFrameDuping==(stale&&current_rdp_type==0));
  }
  tests++;
 }
 printf("PASS %u actual source option cases: 240p managed native clock, unchanged unmanaged options and raw request capture\n",tests);
}
'''
with tempfile.TemporaryDirectory() as d:
 p=Path(d)/'clock.c';p.write_text(src)
 subprocess.run(['cc','-Wall','-Wextra','-Werror','-O2',str(p),'-o',str(p.with_suffix(''))],check=True)
 subprocess.run([str(p.with_suffix(''))],check=True)
