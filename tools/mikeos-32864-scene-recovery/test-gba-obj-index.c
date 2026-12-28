#include <auto-scene.h>
#include <assert.h>
#include <stdio.h>
#include <time.h>
static ASO oldObj[128];static int oldCamX,oldCamY;static bool oldHave;
static void oldReset(void){memset(oldObj,0,sizeof oldObj);oldHave=false;}
static void oldUpdate(int cx,int cy){
 /* A disabled/blanked OBJ plane cannot prove that any record was native-visible. */
 if(!asG||!(asG->memory.io[0]&0x1000)||(asG->memory.io[0]&0x80)){oldReset();return;}
 const uint8_t*p=(const uint8_t*)&asG->video.oam;ASO now[128]={0};
 static const uint8_t sizes[12][2]={{8,8},{16,16},{32,32},{64,64},{16,8},{32,8},{32,16},{64,32},{8,16},{8,32},{16,32},{32,64}};
 for(unsigned j=0;j<128;j++){
  ASO*r=&now[j];r->a=as16(p+j*8);r->b=as16(p+j*8+2);r->c=as16(p+j*8+4);
  unsigned sh=r->a>>14,affine=(r->a>>8)&1;
  if(sh==3||(!affine&&(r->a&0x200))||((r->a>>10)&3)>=2)continue;
  unsigned sz=4*sh+(r->b>>14),dbl=affine&&((r->a>>9)&1);
  r->w=sizes[sz][0]<<dbl;r->h=sizes[sz][1]<<dbl;
  if(affine){unsigned m=(r->b>>9)&31;for(unsigned k=0;k<4;k++)r->mat[k]=as16(p+32*m+8*k+6);}
  int rx=r->b&511,ry=r->a&255;
  /* Common hidden-coordinate sentinels are never admitted as off-LCD. */
  if(rx==240||ry==160)continue;
  r->x=rx>=256?rx-512:rx;r->y=ry+r->h>256?ry-256:ry;
  r->native=asObjNative(r,r->x,r->y);
  if(r->native){r->valid=true;r->wx=cx+r->x;r->wy=cy+r->y;continue;}
  for(int yy=ry;yy>=ry-256;yy-=256)for(int xx=rx;xx>=rx-512;xx-=512)
   if(asObjCanvas(r,xx,yy)&&!asObjNative(r,xx,yy))r->valid=true;
 }
 for(unsigned j=0;j<128;j++){
  ASO*r=&now[j];if(!r->valid||r->native||!oldHave)continue;
  int rx=r->b&511,ry=r->a&255,provedX=0,provedY=0;unsigned total=0;
  /* Both coordinate wraps are considered, but only a unique stationary-in-world
   * match against previously native/proven OAM can choose an exterior alias.
   * This admits top/bottom, corner and x=256..279, with no synthetic sprites. */
  for(int yy=ry;yy>=ry-256;yy-=256)for(int xx=rx;xx>=rx-512;xx-=512){
   if(!asObjCanvas(r,xx,yy)||asObjNative(r,xx,yy))continue;
   int wx=cx+xx,wy=cy+yy;unsigned n=0,duplicates=0;
   for(unsigned k=0;k<128;k++){
    const ASO*q=&oldObj[k];
    if(q->valid&&asObjSame(q,r)&&abs(q->wx-wx)<=4&&abs(q->wy-wy)<=4&&
       (q->side||(q->native&&(cx!=oldCamX||cy!=oldCamY))))++n;
    const ASO*z=&now[k];if(!z->valid||!asObjSame(z,r))continue;
    int zx=z->b&511,zy=z->a&255;bool near=false;
    if(z->native)near=abs(z->wx-wx)<=8&&abs(z->wy-wy)<=8;
    else for(int zz=zy;zz>=zy-256;zz-=256)for(int xx2=zx;xx2>=zx-512;xx2-=512)
     if(asObjCanvas(z,xx2,zz)&&!asObjNative(z,xx2,zz)&&abs(cx+xx2-wx)<=8&&abs(cy+zz-wy)<=8)near=true;
    duplicates+=near;
   }
   if(n==1&&duplicates==1){total++;provedX=xx;provedY=yy;}
  }
  if(total==1){r->side=true;r->x=provedX;r->y=provedY;r->wx=cx+provedX;r->wy=cy+provedY;}
 }
 memcpy(oldObj,now,sizeof(now));oldCamX=cx;oldCamY=cy;oldHave=true;
}

static uint32_t seed=17;
static unsigned rnd(void){seed=1664525u*seed+1013904223u;return seed;}
static uint64_t now(void){struct timespec t;clock_gettime(CLOCK_THREAD_CPUTIME_ID,&t);return (uint64_t)t.tv_sec*1000000000u+t.tv_nsec;}
int main(void){
 static struct GBA g;asG=&g;g.memory.io[0]=0x1000;
 unsigned total=0,side=0;uint64_t a=0,b=0;
 for(unsigned scene=0;scene<96;scene++){
  oldReset();asObjReset();unsigned xw[128],yw[128],attr[128],shape[128],size[128];
  for(unsigned i=0;i<128;i++){xw[i]=rnd()%420;yw[i]=rnd()%340;attr[i]=(rnd()>>10)%24;shape[i]=(rnd()>>18)%3;size[i]=(rnd()>>12)%4;}
  for(int f=0;f<180;f++){
   int cx=20+f*2,cy=15+f;
   for(unsigned i=0;i<128;i++){
    unsigned x=(xw[i]-cx)&511,y=(yw[i]-cy)&255,j=i*4;uint16_t *o=(uint16_t*)&g.video.oam;
    o[j]=y|shape[i]<<14;o[j+1]=x|size[i]<<14;o[j+2]=attr[i]|((i%3)<<10);
    if(i%7==0)o[j]|=0x200;if(i%11==0)o[j+1]|=0x1000;
   }
   uint64_t t=now();oldUpdate(cx,cy);a+=now()-t;t=now();asObjUpdate(cx,cy);b+=now()-t;
   assert(oldHave==asObjHave&&oldCamX==asObjCamX&&oldCamY==asObjCamY);
   assert(!memcmp(oldObj,asObj,sizeof asObj));for(unsigned i=0;i<128;i++)side+=asObj[i].side;total+=128;
  }
 }
 printf("PASS %u exact object records (%u certified exterior), old %.2f ms, indexed %.2f ms\n",total,side,a/1.e6,b/1.e6);
 assert(side>1000);
}
