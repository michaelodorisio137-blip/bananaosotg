#include "mikeos-saturn-contract.h"
#include <assert.h>
#include <stdio.h>
int main(void) {
  int widths[]={320,352,640,704}, heights[]={224,240,256};
  unsigned cases=0;
  for(int w=0;w<4;w++)for(int h=0;h<3;h++)for(int il=0;il<2;il++)for(int force=0;force<2;force++){
    int native=heights[h]*(1+il);
    int ext=mike_saturn_extended_height(widths[w],native,il);
    if(!il && h==0)assert(ext==240);else assert(ext==native);
    MikeSaturnCanvas c=mike_saturn_canvas(widths[w],ext,force);
    int hi=force || widths[w]>320 || ext>240;
    assert(c.w==(hi?640:320) && c.h==(hi?480:240));
    assert(c.x==0 && c.dw==c.w && c.y>=0 && c.dh+c.y*2==c.h);
    if(ext==448) assert(c.dh==448 && c.y==16);
    else assert(c.dh==c.h && c.y==0);
    cases++;
  }
  MikeSaturnFilterState m={0,-1,0};
  mike_saturn_filter_option(&m,0); assert(m.mode==0);
  assert(mike_saturn_filter_button(&m,1,0)&&m.mode==1);
  for(int i=0;i<60;i++)assert(!mike_saturn_filter_button(&m,1,0)&&m.mode==1);
  mike_saturn_filter_option(&m,0); assert(m.mode==1); /* unrelated option update */
  assert(!mike_saturn_filter_button(&m,0,0));
  assert(!mike_saturn_filter_button(&m,1,1)&&m.mode==1); /* diagnostics chord */
  assert(!mike_saturn_filter_button(&m,1,0)&&m.mode==1);
  mike_saturn_filter_button(&m,0,0);
  assert(mike_saturn_filter_button(&m,1,0)&&m.mode==0);
  mike_saturn_filter_option(&m,1);assert(m.mode==1);
  mike_saturn_filter_option(&m,0);assert(m.mode==0);
  printf("PASS %u TVMD canvas/extension cases; L3 edge, hold, R3 chord, live menu option\n",cases);
}
