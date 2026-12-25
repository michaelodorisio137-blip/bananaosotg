#ifndef MIKEOS_AUTO_SCENE_H
#define MIKEOS_AUTO_SCENE_H
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <stdlib.h>
#include <mgba/internal/gba/gba.h>
#define AS_E 0x40000u
#define AS_I 0x8000u
#define AS_MAXP 512
#define AS_MAXC 32
static struct GBA *asG;
static bool asEnabled=true,asActive;
static unsigned asWait,asConfirm,asMoved;
static uint8_t asImage[320*240];
typedef struct {unsigned at,p;} ASP;
typedef struct {unsigned at,p,w,h,m;} ASM;
typedef struct {unsigned at,p,n,m;} AST;
typedef struct {unsigned map,tab,gfx,w,h,n,max; int x,y;} ASC;
static ASC asCandidate;
static unsigned as16(const uint8_t*p){return p[0]|(unsigned)p[1]<<8;}
static unsigned as32(const uint8_t*p){return as16(p)|as16(p+2)<<16;}
static bool asNear(unsigned a,unsigned b){return a>b?a-b<=32:b-a<=32;}
static bool asSame(ASC a,ASC b){return a.map==b.map&&a.tab==b.tab&&a.gfx==b.gfx&&a.w==b.w&&a.h==b.h&&a.n==b.n&&a.max==b.max;}
static bool asTile(const uint8_t*e,ASC c,int x,int y,unsigned*t,unsigned*a){if(x<0||y<0||x>=(int)c.w*24||y>=(int)c.h*24)return false;unsigned mid=as16(e+c.map+4+2*((unsigned)y/24*c.w+(unsigned)x/24));if(mid>=c.n)return false;unsigned q=mid*9+((unsigned)y/8%3)*3+(unsigned)x/8%3;*t=as16(e+c.tab+2+2*q);*a=e[c.tab+2+18*c.n+q];return *t<=c.max && *t<(AS_E-c.gfx)/32 && !(*a&3);}
static bool asGeometry(struct GBA*g,unsigned *sx,unsigned *sy,unsigned*sc,unsigned*ch){const uint16_t*io=g->memory.io;unsigned bc=io[4];if((io[0]&0x87)||!(io[0]&0x100)||(bc&0xc080))return false;*sx=io[8]&255;*sy=io[9]&255;*sc=((bc>>8)&31)*0x800;*ch=((bc>>2)&3)*0x4000;return true;}
static bool asMatch(struct GBA*g,ASC c,unsigned sx,unsigned sy,unsigned sc,unsigned ch,unsigned *budget){const uint8_t*e=(const uint8_t*)g->memory.wram,*v=(const uint8_t*)g->video.vram;if(c.x<0||c.y<0||c.x+239>=(int)c.w*24||c.y+159>=(int)c.h*24)return false;if(as16(e+c.map)!=c.w||as16(e+c.map+2)!=c.h||(as16(e+c.tab)&0x3fff)!=c.n)return false;unsigned count=0;
 for(int y=0;y<160;y+=(y==0?8-(sy&7):8))for(int x=0;x<240;x+=(x==0?8-(sx&7):8)){if(!*budget)return false;--*budget;unsigned z=as16(v+sc+2*((((sy+y)&255)>>3)*32+(((sx+x)&255)>>3)));unsigned addr=ch+(z&1023)*32;if(addr+32>0x10000)return false;const uint8_t*p=v+addr;unsigned t,a;if(!asTile(e,c,c.x+x,c.y+y,&t,&a)||memcmp(p,e+c.gfx+32*t,32))return false;bool nz=false;for(unsigned k=0;k<32;k++)nz|=p[k]!=0;if(nz){if((z>>8&0xfc)!=a)return false;++count;}}
 return count>=100;}
static bool asDiscover(struct GBA*g,unsigned sx,unsigned sy,unsigned sc,unsigned ch,ASC*out){const uint8_t*e=(const uint8_t*)g->memory.wram,*i=(const uint8_t*)g->memory.iwram;ASP p[AS_MAXP];ASM m[AS_MAXC];AST t[AS_MAXC];unsigned np=0,nm=0,nt=0,budget=100000,tries=0;bool found=false;
 for(unsigned j=0;j<AS_I;j+=4){unsigned a=as32(i+j);if(a>=0x02000000u&&a<0x02040000u&&!(a&1)){if(np==AS_MAXP)return false;p[np++]=(ASP){j,a-0x02000000u};}}
 for(unsigned j=0;j<np;j++){unsigned a=p[j].p;if(a+4>AS_E)continue;unsigned w=as16(e+a),h=as16(e+a+2);if(w>=10&&w<=256&&h>=7&&h<=256&&w*h>=100&&w*h<=16384&&a+4+2*w*h<=AS_E){unsigned mx=0,nz=0,k=0;for(;k<w*h;k++){if(!budget--)return false;unsigned v=as16(e+a+4+2*k);if(v>=4096)break;if(v>mx)mx=v;nz+=v!=0;}if(k==w*h&&mx>=30&&nz>=30){if(nm==AS_MAXC)return false;m[nm++]=(ASM){p[j].at,a,w,h,mx};}}
 unsigned n=w&0x3fff;if(n>=30&&n<=4096&&a+2+27*n<=AS_E){unsigned mx=0,k=0;for(;k<9*n;k++){if(!budget--)return false;unsigned q=as16(e+a+2+2*k);if(q>=4096||(e[a+2+18*n+k]&3))break;if(q>mx)mx=q;}if(k==9*n&&mx>=40){if(nt==AS_MAXC)return false;t[nt++]=(AST){p[j].at,a,n,mx};}}}
 for(unsigned j=0;j<nm;j++)for(unsigned k=0;k<nt;k++){if(!asNear(m[j].at,t[k].at)||m[j].m>=t[k].n)continue;for(unsigned l=0;l<np;l++){if(!asNear(p[l].at,t[k].at)||p[l].p+32*(t[k].m+1)>AS_E)continue;ASC c={m[j].p,t[k].p,p[l].p,m[j].w,m[j].h,t[k].n,t[k].m,0,0};for(int y=(int)sy;y+159<(int)c.h*24;y+=256)for(int x=(int)sx;x+239<(int)c.w*24;x+=256){if(++tries>512||!budget)return false;c.x=x;c.y=y;if(!asMatch(g,c,sx,sy,sc,ch,&budget))continue;if(found&&(!asSame(*out,c)||out->x!=x||out->y!=y))return false;*out=c;found=true;}}}
 return found;}
/* Require every metatile touched by the expanded canvas to be valid
 * before using the discovered provider. Out-of-world remains transparent;
 * malformed in-world cells cannot turn into a misleading empty region. */
static bool asExteriorValid(struct GBA*g,ASC c){
 const uint8_t*e=(const uint8_t*)g->memory.wram;int x0=c.x-40,y0=c.y-40,x1=c.x+279,y1=c.y+199;
 if(x0<0)x0=0;if(y0<0)y0=0;if(x1>=(int)c.w*24)x1=c.w*24-1;if(y1>=(int)c.h*24)y1=c.h*24-1;
 for(int y=y0/8*8;y<=y1;y+=8)for(int x=x0/8*8;x<=x1;x+=8){unsigned t,a;if(!asTile(e,c,x,y,&t,&a))return false;}
 return true;
}
typedef struct {uint16_t a,b,c; int x,y,w,h,wx,wy; bool valid,native,side;} ASO;
static ASO asObj[128];static int asObjCamX;static bool asObjHave;
static void asObjReset(void){memset(asObj,0,sizeof(asObj));asObjHave=false;}
static void asObjUpdate(int cx,int cy){const uint8_t*p=(const uint8_t*)&asG->video.oam;ASO now[128]={0};static const uint8_t sizes[12][2]={{8,8},{16,16},{32,32},{64,64},{16,8},{32,8},{32,16},{64,32},{8,16},{8,32},{16,32},{32,64}};for(unsigned j=0;j<128;j++){ASO*r=&now[j];r->a=as16(p+j*8);r->b=as16(p+j*8+2);r->c=as16(p+j*8+4);unsigned sh=r->a>>14;if(sh==3||(r->a&0x300)||((r->a>>10)&3)>=2)continue;unsigned sz=4*sh+(r->b>>14);r->w=sizes[sz][0];r->h=sizes[sz][1];r->x=r->b&511;r->y=r->a&255;if(r->x>=256)r->x-=512;if(r->y+r->h>256)r->y-=256;if(r->y>=160||r->y+r->h<=0||r->x==240||r->x>=280||r->x+r->w<=-40)continue;r->valid=true;r->native=r->x<240&&r->x+r->w>0;r->wx=cx+r->x;r->wy=cy+r->y;}
 for(unsigned j=0;j<128;j++){ASO*r=&now[j];if(!r->valid||r->native||!asObjHave)continue;unsigned n=0,duplicates=0;for(unsigned k=0;k<128;k++){const ASO*q=&asObj[k];if(q->valid&&(q->a&0xff00)==(r->a&0xff00)&&(q->b&0xfe00)==(r->b&0xfe00)&&q->c==r->c&&abs(q->wx-r->wx)<=4&&abs(q->wy-r->wy)<=4&&(q->side||(q->native&&cx!=asObjCamX)))++n;const ASO*z=&now[k];if(z->valid&&(z->a&0xff00)==(r->a&0xff00)&&(z->b&0xfe00)==(r->b&0xfe00)&&z->c==r->c&&abs(z->wx-r->wx)<=8&&abs(z->wy-r->wy)<=8)++duplicates;}r->side=n==1&&duplicates==1;}
 memcpy(asObj,now,sizeof(now));asObjCamX=cx;asObjHave=true;}
bool azAutoSceneSideObj(unsigned i,uint16_t a,uint16_t b,uint16_t c){return asActive&&i<128&&asObj[i].side&&asObj[i].a==a&&asObj[i].b==b&&asObj[i].c==c;}
static void asReset(void){asActive=false;asObjReset();asConfirm=asMoved=asWait=0;memset(&asCandidate,0,sizeof(asCandidate));}
void azAutoSceneInit(struct GBA*g){asG=g;asReset();}
void azAutoSceneEnable(bool enabled){asEnabled=enabled;asReset();}
bool azAutoSceneEnabled(void){return asEnabled;}
bool azAutoScenePrepare(void){asActive=false;if(!asEnabled||!asG)return false;unsigned sx,sy,sc,ch;if(!asGeometry(asG,&sx,&sy,&sc,&ch)){asReset();return false;}ASC c=asCandidate;if(asConfirm){int dx=(int8_t)(sx-c.x),dy=(int8_t)(sy-c.y);unsigned budget=2000;if(abs(dx)<=32&&abs(dy)<=32){c.x+=dx;c.y+=dy;if(asMatch(asG,c,sx,sy,sc,ch,&budget)&&asExteriorValid(asG,c)){asMoved|=dx||dy;if(asConfirm<3)++asConfirm;asCandidate=c;asObjUpdate(c.x,c.y);asActive=asConfirm>=3&&asMoved;return asActive;}}asReset();asWait=29;return false;}if(asWait){--asWait;return false;}if(!asDiscover(asG,sx,sy,sc,ch,&c)||!asExteriorValid(asG,c)){asWait=29;return false;}asCandidate=c;asObjUpdate(c.x,c.y);asConfirm=1;return false;}
bool azAutoSceneActive(void){return asActive;}
int azAutoSceneIndex(int x,int y){if(!asActive)return -1;const uint8_t*e=(const uint8_t*)asG->memory.wram;int wx=asCandidate.x+x,wy=asCandidate.y+y;unsigned t,a;if(!asTile(e,asCandidate,wx,wy,&t,&a))return 0;unsigned px=(wx&7)^((a&4)?7:0),py=(wy&7)^((a&8)?7:0);unsigned v=e[asCandidate.gfx+t*32+py*4+px/2],n=v>>(4*(px&1))&15;return n?(a>>4)*16+n:0;}
const uint8_t*azAutoSceneImage(void){if(!asActive)return NULL;for(int y=0;y<240;y++)for(int x=0;x<320;x++)asImage[y*320+x]=azAutoSceneIndex(x-40,y-40);return asImage;}
#endif
