#include <assert.h>
#include <stdio.h>
#include <stdint.h>
#include "world-cache.h"
static struct wc_cache c;
static uint32_t rnd=12345;
static unsigned rng(void){rnd^=rnd<<13;rnd^=rnd>>17;rnd^=rnd<<5;return rnd;}
int main(void){
    unsigned long checks=0;
    for(unsigned f=0;f<1000;f++){
       if(f%17==0)wc_flush(&c);
       // mix negative positions, near boundary and normal positive world positions.
       if(f%3==0){c.wx=(int32_t)(rng()%2048)-1024;c.wy=(int32_t)(rng()%2048)-1024;}
       else{c.wx+=(int)(rng()%49)-24;c.wy+=(int)(rng()%49)-24;}
       c.epoch=c.epoch?c.epoch:1;c.frame+=(rng()%8)+1;c.active=f%23!=0;
       for(int y=-48;y<192;y+=11){
          for(int x=-82;x<240;x+=8){
             if((rng()&7u)==0)continue;
             wc_put(&c,x,y,rng());
             if(rng()&1u){struct wc_pixel*p=wc_slot(&c,c.wx+x,c.wy+y);p->frame-=130;}
          }
          struct wc_reader row=wc_row_reader(&c,y);
          for(int x=-80;x<240;x++){
             uint32_t a=7,b=7;bool aa=wc_get(&c,x,y,&a),bb=wc_row_get(&row,x,&b);
             assert(aa==bb&&a==b);
             assert(wc_live_unique(&c,x,y)==wc_row_live_unique(&row,x));checks++;
          }
       }
    }
    assert(!wc_row_reader(NULL,0).p);
    printf("PASS %lu scalar vs row world-cache comparisons\n",checks);
}
