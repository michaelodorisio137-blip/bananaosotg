from pathlib import Path
import sys,subprocess,tempfile
p=Path(sys.argv[1])/'plugins/gpu_neon/psx_gpu/psx_gpu_simd.c'
s=p.read_text()
a=s[s.index('static inline int az_weight('):s.index('static inline void az_capture_weights(')]
b=s[s.index('static inline u16 az_same_coverage('):s.index('static void az_filtered_blocks(')]
test=r'''
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
typedef uint32_t u32;typedef uint16_t u16;typedef uint8_t u8;
'''+a+b+r'''
int main(){
  assert(az_weight((10<<16)+0x8000,0,15,255)==0);
  assert(az_weight((10<<16)+0xc000,0,15,255)==64);
  assert(az_weight((10<<16)+0x4000,0,15,255)==-64);
  assert(az_weight((15<<16)+0xc000,0,15,255)==0);
  assert(az_weight((7<<16)+0xc000,0,15,7)==0);
  assert(az_weight((8<<16)+0x4000,0,15,7)==0);
  assert(az_bilinear(0,31,992,31744,127,127)==0);
  assert(az_bilinear(0x801f,992,0,31744,80,80)==0x801f);
  assert(az_bilinear(31,0x8000|992,0,0,80,80)==31);
  assert(az_bilinear(31,992,31,992,-128,0)==(16|(16<<5)));
  assert(az_bilinear(31,992,31744,0x7fff,0,0)==31);
  printf("PASS fractional UV phase, texture window/primitive clipping, transparency/STP, true interpolation\n");
}
'''
with tempfile.TemporaryDirectory() as d:
 c=Path(d)/'unit.c';c.write_text(test)
 subprocess.run(['cc','-O2','-Wall','-Wextra','-Werror',str(c),'-o',str(Path(d)/'unit')],check=True)
 subprocess.run([str(Path(d)/'unit')],check=True)
