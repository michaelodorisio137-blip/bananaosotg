#include <auto-scene.h>
#include <dkc-world.h>
#include <assert.h>
#include <stdio.h>
static uint32_t rng=77;
static uint32_t next(void){rng=rng*1664525u+1013904223u;return rng;}
static void wr16(uint8_t*p,unsigned n){p[0]=n;p[1]=n>>8;}
static void wr32(uint8_t*p,unsigned n){wr16(p,n);wr16(p+2,n>>16);}
static void init(struct GBA*g){
 memset(g,0,sizeof*g);g->memory.iwram=calloc(1,AS_I);g->memory.wram=calloc(1,AS_E);g->video.vram=calloc(1,0x18000);
 assert(g->memory.iwram&&g->memory.wram&&g->video.vram);azAutoSceneInit(g);azAutoSceneEnable(true);
}
static void fini(struct GBA*g){azAutoSceneInit(NULL);free(g->memory.iwram);free(g->memory.wram);free(g->video.vram);}
static void raster(struct GBA*g,WSC c,unsigned mode,unsigned other){
 uint8_t*v=(uint8_t*)g->video.vram;const uint8_t*e=wsMemory(g,c);
 unsigned sx=c.x&(c.sw-1),sy=c.y&(c.sh-1),bg=c.bg;
 g->memory.io[0]=(0x100u<<bg)|other|mode;
 g->memory.io[4+bg]=((c.sc/0x800)<<8)|((c.ch/0x4000)<<2)|(c.deep?0x80:0)|(c.sw==512?0x4000:0)|(c.sh==512?0x8000:0);
 g->memory.io[8+2*bg]=sx;g->memory.io[9+2*bg]=sy;
 for(int y=0;y<160;y+=y?8:8-(sy&7))for(int x=0;x<240;x+=x?8:8-(sx&7)){
  unsigned word;assert(wsWord(e,c,c.x+x,c.y+y,&word));unsigned tx=((sx+x)&(c.sw-1))/8,ty=((sy+y)&(c.sh-1))/8;
  unsigned block=ty/32*(c.sw/256)+tx/32;wr16(v+c.sc+block*0x800+2*((ty&31)*32+(tx&31)),word);
 }
}
static unsigned oracle(const uint8_t*e,const uint8_t*v,WSC c,int x,int y){
 x+=c.x;y+=c.y;if(x<0||y<0||x>=(int)c.w*8||y>=(int)c.h*8)return 0;
 unsigned index=(unsigned)y/8*c.w+(unsigned)x/8,word=e[c.offset+4+2*index]|(unsigned)e[c.offset+5+2*index]<<8;
 unsigned a=x%8,b=y%8;if(word&0x400)a=7-a;if(word&0x800)b=7-b;
 if(c.deep)return v[c.ch+(word%1024)*64+b*8+a];
 unsigned p=v[c.ch+(word%1024)*32+b*4+a/2];p=a%2?p/16:p%16;
 return p?p+(word/4096)*16:0;
}
static void scene(unsigned bg,unsigned deep,unsigned small,unsigned mode,unsigned other){
 struct GBA g;init(&g);
 uint8_t*i=(uint8_t*)g.memory.iwram,*v=(uint8_t*)g.video.vram;
 WSC c={.offset=0x2000,.w=112,.h=53,.sw=bg&1?512:256,.sh=bg&2?512:256,.sc=0xc000,.ch=0,.x=503,.y=103,.bg=bg,.deep=deep,.small=small};
 uint8_t*e=(uint8_t*)wsMemory(&g,c);wr16(e+c.offset,c.w);wr16(e+c.offset+2,c.h);
 for(unsigned j=0;j<c.w*c.h;j++)wr16(e+c.offset+4+2*j,((next()>>16)&0xfcff)|1);
 for(unsigned j=0;j<16384;j++)v[j]=(uint8_t)(next()>>24);
 wr32(i+0x700,(small?0x03000000u:0x02000000u)+c.offset);
 int active=0;
 for(unsigned f=0;f<42;f++){
  if(f){c.x+=2;c.y+=1;}raster(&g,c,mode,other);active=azAutoScenePrepare();if(active)break;
 }
 assert(active&&wsActive&&azAutoSceneLayer()==(int)bg&&wsCandidate.small==small&&wsCandidate.deep==deep);
 assert(wsCandidate.x==c.x&&wsCandidate.y==c.y);
 const uint8_t*img=azAutoSceneImage();assert(img);
 unsigned count=0;
 for(int y=-40;y<200;y++)for(int x=-40;x<280;x++){assert(img[(y+40)*320+x+40]==oracle(e,v,c,x,y));count++;}
 unsigned tx=(c.x&(c.sw-1))/8,ty=(c.y&(c.sh-1))/8,block=ty/32*(c.sw/256)+tx/32;
 v[c.sc+block*0x800+2*((ty&31)*32+(tx&31))]^=1;
 assert(!azAutoScenePrepare()&&!azAutoSceneActive()&&azAutoSceneLayer()==-1);
 fini(&g);printf("PASS BG%u mode%u %u-bit %s RAM map, %u exact pixels and mismatch drop\n",bg,mode,deep?8:4,small?"internal":"external",count);
}
static void clear_objs(struct GBA*g){
 uint8_t*p=(uint8_t*)&g->video.oam;memset(p,0,1024);
 for(unsigned i=0;i<128;i++)wr16(p+8*i,0x200);
}
static void put(struct GBA*g,unsigned slot,unsigned aa,int x,int y,unsigned bb,unsigned cc){
 uint8_t*p=(uint8_t*)&g->video.oam+8*slot;
 wr16(p,aa|(y&255));wr16(p+2,bb|(x&511));wr16(p+4,cc);
}
static void test_obj(unsigned aa,unsigned bb,int x,int y,int dx,int dy,bool expected,bool duplicate,bool altered){
 struct GBA g;init(&g);g.memory.io[0]=0x1000;clear_objs(&g);asActive=true;
 put(&g,4,aa,x,y,bb,7);
 if(aa&0x100){unsigned m=(bb>>9)&31;uint8_t*p=(uint8_t*)&g.video.oam;wr16(p+32*m+6,0x100);wr16(p+32*m+30,0x100);}
 asObjUpdate(100,100);clear_objs(&g);
 put(&g,9,aa,x+dx,y+dy,bb,7);
 if(duplicate)put(&g,10,aa,x+dx,y+dy,bb,7);
 if(aa&0x100){unsigned m=(bb>>9)&31;uint8_t*p=(uint8_t*)&g.video.oam;wr16(p+32*m+6,altered?0x200:0x100);wr16(p+32*m+30,0x100);}
 asObjUpdate(100-dx,100-dy);
 int sx=-999,sy=-999;unsigned pa=aa|((y+dy)&255),pb=bb|((x+dx)&511);
 assert(azAutoSceneObjPosition(9,pa,pb,7,&sx,&sy)==expected);
 if(expected){assert(sx==x+dx&&sy==y+dy);assert(!azAutoSceneObjPosition(4,pa,pb,7,&sx,&sy));assert(!azAutoSceneObjPosition(9,pa,pb,8,&sx,&sy));}
 fini(&g);
}
static void disabled_obj(void){
 struct GBA g;init(&g);clear_objs(&g);asActive=true;put(&g,4,0,238,20,0,7);
 asObjUpdate(100,100);g.memory.io[0]=0x1000;clear_objs(&g);put(&g,9,0,246,20,0,7);asObjUpdate(92,100);
 assert(!azAutoSceneSideObj(9,20,246,7));fini(&g);
 puts("PASS disabled OBJ plane cannot seed an exterior record");
}
static void hud(void){
 struct GBA g;init(&g);
 g.memory.io[0]=0x300;g.memory.io[4]=0x1c00;g.memory.io[5]=0x1e02;
 uint8_t*v=(uint8_t*)g.video.vram;memset(v+32,0x11,32);
 for(unsigned i=0;i<9;i++)wr16(v+0xe000+2*i,1);
 for(unsigned f=0;f<4;f++){asHudUpdate(&g,1,100+6*f,100);if(f<3)assert(!azSceneHudMask());}
 assert(azSceneHudMask()==1);
 wr16(v+0xe000+2*(8*32+10),1);asHudUpdate(&g,1,124,100);assert(!azSceneHudMask());
 wr16(v+0xe000+2*(8*32+10),0);for(unsigned f=0;f<4;f++)asHudUpdate(&g,1,130+6*f,100);assert(azSceneHudMask()==1);
 g.memory.io[8]=1;asHudUpdate(&g,1,154,100);assert(!azSceneHudMask());
 g.memory.io[8]=0;for(unsigned f=0;f<4;f++)asHudUpdate(&g,1,160+6*f,100);assert(azSceneHudMask()==1);
 azAutoSceneEnable(false);assert(!azSceneHudMask());fini(&g);
 puts("PASS stationary foreground edge HUD qualifies after motion; center scenery, scroll change and toggle invalidate mask");
}
static void dkc_gate(void){
 struct GBA g;init(&g);
 azDkcTiles=calloc(2,32);azDkcRaw=calloc(1,2+27);azDkcLayout=calloc(1,4+2*168*16);assert(azDkcTiles&&azDkcRaw&&azDkcLayout);
 azDkcG=&g;azDkcW=168;azDkcH=16;azDkcN=1;azDkcTileCount=2;
 memset(azDkcTiles+32,0x21,32);for(unsigned i=0;i<9;i++){wr16(azDkcRaw+2+2*i,1);azDkcRaw[2+18+i]=0x10;}
 uint8_t*v=(uint8_t*)g.video.vram;memcpy(v+32,azDkcTiles+32,32);
 for(unsigned i=0;i<1024;i++)wr16(v+0xf800+i*2,0x1001);
 g.memory.io[0]=0x100;g.memory.io[4]=0x1f01;g.memory.io[8]=130;g.memory.io[9]=144;
 g.memory.iwram[0x1a8/4]=130<<8;g.memory.iwram[0x1ac/4]=144<<8;
 assert(azDkcWorldPrepare()&&azDkcWorldActive()&&azDkcWorldLayer()==0);
 assert(azDkcWorldSideObj(0,1,241,10,8,8)&&azDkcWorldIndex(1,0)==18);
 azAutoSceneEnable(false);assert(!azDkcWorldActive()&&azDkcWorldLayer()==-1&&!azDkcWorldImage());
 assert(!azDkcWorldSideObj(0,1,241,10,8,8)&&azDkcWorldIndex(1,0)==-1&&!azDkcWorldPrepare());
 azAutoSceneEnable(true);assert(azDkcWorldPrepare());
 azDkcWorldClose();fini(&g);puts("PASS known DKC provider now obeys Scene Layout switch");
}
int main(void){
 scene(0,1,0,0,0);scene(1,1,1,1,0);scene(2,1,0,0,0x100);scene(3,0,1,0,0);scene(1,0,0,1,0);
 test_obj(0,0,238,20,32,0,true,false,false); /* right beyond 255 */
 test_obj(0,0,100,158,0,12,true,false,false); /* below LCD */
 test_obj(0,0,100,4,0,-24,true,false,false); /* above LCD via wrap */
 test_obj(0,0,238,158,8,12,true,false,false); /* corner */
 test_obj(0x100,7<<9,238,20,16,0,true,false,false); /* affine exact transform */
 test_obj(0x100,7<<9,238,20,16,0,false,false,true); /* changed transform */
 test_obj(0,0,238,20,8,0,false,true,false); /* duplicate */
 test_obj(0,0,238,20,2,0,false,false,false); /* hidden sentinel */
 test_obj(0,0,150,158,0,2,false,false,false); /* hidden sentinel */
 test_obj(0,0,246,20,8,0,false,false,false); /* never native */
 puts("PASS ten OAM cases: right, top, bottom, corner, affine, matrix mutation, duplicate, sentinel, no native proof");
 disabled_obj();hud();dkc_gate();return 0;
}
