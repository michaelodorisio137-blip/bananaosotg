#include <assert.h>
#include <stdio.h>
#include "mike_reset.h"
int main(void){
 struct mike_reset s={0}; for(int i=0;i<300;i++)mike_reset_scanout(&s,1);
 assert(!s.fields&&!mike_reset_start(&s,1));
 assert(!mike_reset_write(&s,MIKE_RESET_ADDRESS,MIKE_RESET_MAGIC,UINT32_MAX));s.seen_empty=1;
 for(unsigned i=0;i<MIKE_RESET_FIELDS-1;i++){mike_reset_scanout(&s,1);assert(!mike_reset_start(&s,1));}
 mike_reset_scanout(&s,0);assert(s.fields==MIKE_RESET_FIELDS-1);mike_reset_scanout(&s,1);
 assert(!mike_reset_start(&s,1));assert(!mike_reset_start(&s,0));assert(mike_reset_start(&s,1));assert(!mike_reset_start(&s,1));
 assert(!mike_reset_write(&s,MIKE_RESET_ADDRESS,MIKE_RESET_MAGIC,0xff));assert(!mike_reset_write(&s,MIKE_RESET_ADDRESS+4,MIKE_RESET_MAGIC,UINT32_MAX));
 assert(!mike_reset_write(&s,MIKE_RESET_ADDRESS,1,UINT32_MAX));assert(mike_reset_write(&s,MIKE_RESET_ADDRESS,MIKE_RESET_MAGIC,UINT32_MAX));assert(!mike_reset_write(&s,MIKE_RESET_ADDRESS,MIKE_RESET_MAGIC,UINT32_MAX));
 puts("PASS: original fresh Start and exact one-shot guest NDD reset gate");return 0;
}
