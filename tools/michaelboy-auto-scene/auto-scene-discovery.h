#ifndef AUTO_SCENE_DISCOVERY_H
#define AUTO_SCENE_DISCOVERY_H
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <string.h>
#include <stdlib.h>
#define AD_MAX 64
#define AD_GRID 100
/* Worker-only optional cancellation/deadline hook. */
static bool (*ad_cancelled)(void);
static bool ad_cancel_now(void){return ad_cancelled&&ad_cancelled();}
struct admem {const uint8_t *p; size_t n;};
struct adgrid {uint8_t w,h,fmt,px,py,sx,sy;int x0,y0;uint8_t q[AD_GRID][8];};
struct adhyp {int base,origin,x0,y0,attr_base;uint8_t attr_reg;uint8_t fmt,px,py,tr,mr,stride_hi,stride_lo,page,col;unsigned hit,total;};
struct adresult {struct adhyp h[AD_MAX];unsigned n;bool overflow;};
static int ad_floor16(int x){return x>=0?x/16:-((-x+15)/16);}
static int ad_mod16(int x){return x-ad_floor16(x)*16;}
static int ad_stride(struct adhyp h){return 256*h.stride_hi+h.stride_lo;}
static int ad_index(struct adhyp h,int i,int j){int a=h.col+i;return h.origin+j*ad_stride(h)+(h.page?ad_floor16(a)*256+ad_mod16(a)-h.col:i);}
static void ad_grid(struct adgrid*g,const uint8_t*v,unsigned ctrl,int sx,int sy,int fmt,int px,int py){memset(g,0,sizeof *g);g->fmt=fmt;g->px=px;g->py=py;g->sx=sx;g->sy=sy;int x=(sx+7)/8,y=(sy+7)/8;x+=((x&1)!=px);y+=((y&1)!=py);g->x0=x*8-sx;g->y0=y*8-sy;unsigned map=(ctrl&8)?0x1c00:0x1800;for(int j=y;j<(sy+144)/8-1;j+=2){unsigned row=0;for(int i=x;i<(sx+160)/8-1;i+=2){uint8_t *q=g->q[(unsigned)g->h*10+row++];unsigned k=0;for(int dy=0;dy<2;dy++)for(int dx=0;dx<2;dx++){unsigned p=map+((j+dy)&31)*32+((i+dx)&31);if(fmt==8)q[k++]=v[8192+p];q[k++]=v[p];}}g->w=row;g->h++;}}
static unsigned ad_grade(struct adhyp h,const struct adgrid*g,const struct admem m[3],int ox,int oy){unsigned n=0;for(unsigned j=0;j<g->h;j++)for(unsigned i=0;i<g->w;i++){int p=ad_index(h,(int)i+ox,(int)j+oy);if(p<0||(size_t)p>=m[h.mr].n)continue;size_t a=h.base+(size_t)m[h.mr].p[p]*h.fmt;if(a+h.fmt<=m[h.tr].n&&!memcmp(m[h.tr].p+a,g->q[j*10+i],h.fmt))n++;}return n;}
static unsigned ad_find(struct admem m,const uint8_t*q,unsigned len,int*out,unsigned cap){unsigned n=0;size_t pos=0;while(pos+len<=m.n){if(ad_cancel_now())return 0;const uint8_t*p=memmem(m.p+pos,m.n-pos,q,len);if(!p)break;if(n==cap)return 0;out[n++]=p-m.p;pos=(size_t)(p-m.p)+1;}return n;}
struct adocc {uint8_t q[8];unsigned n[3];int pos[3][64];};
struct adanchor {unsigned score;uint8_t r,y,x,a,b,c;};
static bool ad_eq(struct adhyp a,struct adhyp b){return a.base==b.base&&a.origin==b.origin&&a.fmt==b.fmt&&a.px==b.px&&a.py==b.py&&a.tr==b.tr&&a.mr==b.mr&&ad_stride(a)==ad_stride(b)&&a.page==b.page&&a.col==b.col&&a.attr_base==b.attr_base&&a.attr_reg==b.attr_reg;}
static void ad_add(struct adresult*o,struct adhyp h){for(unsigned i=0;i<o->n;i++)if(ad_eq(o->h[i],h))return;if(o->n==AD_MAX){o->overflow=true;return;}o->h[o->n++]=h;}
static void ad_try(struct adresult*out,const struct adgrid*g,const struct admem m[3],int tr,int base,int mr,int pos,int ax,int ay,int stride,int page,int col){struct adhyp h={.base=base,.attr_base=-1,.x0=g->x0,.y0=g->y0,.fmt=g->fmt,.px=g->px,.py=g->py,.tr=tr,.mr=mr,.stride_hi=stride>>8,.stride_lo=stride&255,.page=page,.col=page?ad_mod16(col-ax):0};int a=col-ax;h.origin=pos-ay*stride+(page?ad_floor16(a)*256+ad_mod16(a)-col:-ax);unsigned total=g->w*g->h,n=ad_grade(h,g,m,0,0);if(n*100>=total*93){h.hit=n;h.total=total;ad_add(out,h);}}
static bool ad_discover_grid(struct adresult*out,const struct adgrid*g,const struct admem m[3],unsigned *budget){struct adocc oc[AD_GRID];uint8_t ids[AD_GRID]={0};unsigned no=0;for(unsigned y=0;y<g->h;y++)for(unsigned x=0;x<g->w;x++){unsigned slot=y*10+x,i=0;for(;i<no;i++)if(!memcmp(oc[i].q,g->q[slot],g->fmt))break;if(i==no){memset(&oc[i],0,sizeof oc[i]);memcpy(oc[i].q,g->q[slot],g->fmt);for(unsigned r=0;r<3;r++)oc[i].n[r]=ad_find(m[r],oc[i].q,g->fmt,oc[i].pos[r],64);no++;}ids[slot]=i;}if(no<6)return true;struct adanchor a[18];unsigned na=0;for(unsigned y=0;y<g->h;y++)for(unsigned x=0;x+2<g->w;x++){unsigned p=y*10+x,u=ids[p],v=ids[p+1],w=ids[p+2];if(u==v||u==w||v==w)continue;for(unsigned r=0;r<3;r++){if(!oc[u].n[r]||!oc[v].n[r]||!oc[w].n[r])continue;unsigned score=oc[u].n[r]+oc[v].n[r]+oc[w].n[r];unsigned j=0;while(j<na&&a[j].score<=score)j++;if(j>=18)continue;unsigned end=na<18?na++:17;for(;end>j;end--)a[end]=a[end-1];a[j]=(struct adanchor){score,r,y,x,u,v,w};}}
static const unsigned strides[]={8,12,16,20,24,32,40,48,64,80,96,128,160,256};for(unsigned ai=0;ai<na;ai++){struct adanchor z=a[ai];unsigned r=z.r;struct adocc *u=&oc[z.a],*v=&oc[z.b],*w=&oc[z.c];for(unsigned i=0;i<u->n[r];i++)for(unsigned j=0;j<v->n[r];j++)for(unsigned k=0;k<w->n[r];k++){if(!*budget||ad_cancel_now())return false;--*budget;int first=u->pos[r][i],d1=v->pos[r][j]-first,d2=w->pos[r][k]-first;if(d1%g->fmt||d2%g->fmt)continue;d1/=g->fmt;d2/=g->fmt;if(d1<=-256||d1>=256||d2<=-256||d2>=256)continue;for(int id=0;id<256;id++){int base=first-id*g->fmt;if(base<0||(size_t)base+256*g->fmt>m[r].n||id+d1<0||id+d1>255||id+d2<0||id+d2>255)continue;if(!*budget||ad_cancel_now())return false;--*budget;uint8_t seq[3]={id,id+d1,id+d2};for(int mr=0;mr<2;mr++){int mp[24];unsigned nm=ad_find(m[mr],seq,3,mp,24);for(unsigned t=0;t<nm;t++){if(*budget<28)return false;*budget-=28;for(unsigned s=0;s<sizeof strides/sizeof *strides;s++)ad_try(out,g,m,r,base,mr,mp[t],z.x,z.y,strides[s],0,0);for(int c=0;c<14;c++)ad_try(out,g,m,r,base,mr,mp[t],z.x,z.y,16,1,c);if(out->overflow)return false;}}}}}return true;}
static bool ad_q(struct adhyp h,const struct admem m[3],int x,int y,bool cgb,uint8_t*q,uint8_t*id){int p=ad_index(h,x,y);if(p<0||(size_t)p>=m[h.mr].n)return false;*id=m[h.mr].p[p];size_t a=h.base+(size_t)*id*h.fmt;if(a+h.fmt>m[h.tr].n)return false;const uint8_t*t=m[h.tr].p+a;if(h.fmt==8){memcpy(q,t,8);return true;}if(!cgb){memcpy(q,t,4);return true;}if(h.attr_base<0)return false;size_t b=h.attr_base+4u*(*id);if(b+4>m[h.attr_reg].n)return false;for(int i=0;i<4;i++){q[i*2]=m[h.attr_reg].p[b+i];q[i*2+1]=t[i];}return true;}
static unsigned ad_fullgrade(struct adhyp h,const struct adgrid*g,const struct admem m[3],int ox,int oy,bool cgb){unsigned hits=0;for(unsigned y=0;y<g->h;y++)for(unsigned x=0;x<g->w;x++){uint8_t q[8],id;if(ad_q(h,m,x+ox,y+oy,cgb,q,&id)&&!memcmp(q,g->q[y*10+x],cgb?8:4))hits++;}return hits;}
static bool ad_attrs(struct adresult*out,struct adhyp h,const struct adgrid*g,const struct admem m[3],unsigned*budget){unsigned total=g->w*g->h;bool done[256]={0};for(unsigned y=0;y<g->h;y++)for(unsigned x=0;x<g->w;x++){int cell=ad_index(h,x,y);if(cell<0||(size_t)cell>=m[h.mr].n)continue;unsigned id=m[h.mr].p[cell];if(done[id])continue;done[id]=true;const uint8_t*src=g->q[y*10+x];uint8_t attr[4]={src[0],src[2],src[4],src[6]};for(int r=0;r<3;r++){int found[256];unsigned n=ad_find(m[r],attr,4,found,256);for(unsigned j=0;j<n;j++){if(!*budget||ad_cancel_now())return false;--*budget;int base=found[j]-4*(int)id;if(base<0||(size_t)base+1024>m[r].n)continue;h.attr_base=base;h.attr_reg=r;bool dup=false;for(unsigned k=0;k<out->n;k++)if(ad_eq(h,out->h[k])){dup=true;break;}if(dup)continue;unsigned hit=ad_fullgrade(h,g,m,0,0,true);if(hit*100>=total*93){h.hit=hit;h.total=total;ad_add(out,h);if(out->overflow)return false;}}}}return true;}
struct adtags{const uint32_t *site,*time;size_t n;};
struct adprov{uint32_t writer[16],lo,hi;unsigned n;int base,last,w,h,row,col;bool valid;};
static bool ad_tag(const struct adprov*p,const struct adtags*t,int cell){
 if(cell<0||(size_t)cell>=t->n||!t->site[cell]||!t->time[cell]||t->time[cell]<p->lo||t->time[cell]>p->hi)return false;
 for(unsigned k=0;k<p->n;k++)if(p->writer[k]==t->site[cell])return true;return false;
}
static int ad_provenance(struct adprov*p,struct adhyp h,const struct adgrid*g,const struct admem m[3],const struct adtags tags[2],bool cgb){
 memset(p,0,sizeof *p);const struct adtags*t=&tags[h.mr];int cells[AD_GRID];unsigned n=0;
 for(unsigned y=0;y<g->h;y++)for(unsigned x=0;x<g->w;x++){
  int z=ad_index(h,x,y);uint8_t q[8],id;
  if(z>=0&&(size_t)z<t->n&&t->site[z]&&t->time[z]&&ad_q(h,m,x,y,cgb,q,&id)&&!memcmp(q,g->q[y*10+x],cgb?8:4))cells[n++]=z;
 }
 unsigned total=g->w*g->h;if(n<64||n*100<total*80)return false;
 uint32_t lo=0;unsigned best=0;
 for(unsigned j=0;j<n;j++){uint32_t v=t->time[cells[j]];unsigned hit=0;for(unsigned k=0;k<n;k++)if(t->time[cells[k]]>=v&&t->time[cells[k]]-v<=8)hit++;if(hit>best){best=hit;lo=v;}}
 if(best<64||best*100<n*80)return false;p->lo=lo>2?lo-2:1;p->hi=lo+10;
 for(unsigned j=0;j<n;j++){int z=cells[j];if(t->time[z]<lo||t->time[z]>lo+8)continue;uint32_t v=t->site[z];unsigned k=0;while(k<p->n&&p->writer[k]!=v)k++;if(k==p->n){if(p->n>=16)return false;p->writer[p->n++]=v;}}
 p->base=-1;p->last=-1;unsigned good=0;for(unsigned j=0;j<t->n;j++)if(ad_tag(p,t,j)){if(p->base<0)p->base=j;p->last=j;good++;}
 if(p->base<0||h.origin<p->base||h.origin>p->last)return false;
 int stride=ad_stride(h),off=h.origin-p->base;
 if(h.page){if(good*4<(unsigned)(p->last-p->base+1)*3)return 0;if(h.col!=off%16)return -1;p->w=((p->last-p->base+256)/256)*16;p->h=16;p->row=(off%256)/16;p->col=off/256*16+h.col;}
 else{unsigned freqs[257]={0};p->h=(p->last-p->base)/stride+1;p->row=off/stride;p->col=off%stride;
 for(int r=0;r<p->h;r++){int cell=p->base+r*stride,w=0;while(w<stride&&ad_tag(p,t,cell+w))w++;if(w>=(int)g->w)freqs[w]++;}
 unsigned freq=0;for(int w=1;w<=stride;w++)if(freqs[w]>freq){freq=freqs[w];p->w=w;}if(freq<3)return false;}
 if(p->row<0||p->row+g->h>p->h||p->col<0||p->col+g->w>p->w)return -1;return p->valid=true;
}
static bool ad_proved_cell(struct adhyp h,const struct adprov*p,const struct adtags tags[2],int x,int y){
 if(!p->valid||p->col+x<0||p->col+x>=p->w||p->row+y<0||p->row+y>=p->h)return false;
 int z=ad_index(h,x,y);return z>=p->base&&z<=p->last&&ad_tag(p,&tags[h.mr],z);
}
struct adtrack {struct adhyp h;struct adprov p;uint8_t known[32],seen[512];unsigned frames;};
static bool ad_bit(const uint8_t*b,unsigned i){return !!(b[i>>3]&(1u<<(i&7)));}
static void ad_mark(uint8_t*b,unsigned i){b[i>>3]|=1u<<(i&7);}
static int ad_seenidx(int x,int y){return (x>=-32&&x<32&&y>=-32&&y<32)?(y+32)*64+x+32:-1;}
static bool ad_track_frame(struct adtrack*s,const struct adgrid*g,const struct admem m[3],bool cgb,int accx,int accy){
 int dx=g->x0+accx-s->h.x0,dy=g->y0+accy-s->h.y0;if(dx%16||dy%16)return false;int ox=dx/16,oy=dy/16;
 unsigned hit=ad_fullgrade(s->h,g,m,ox,oy,cgb),total=g->w*g->h;if(total<56||hit*100<total*93)return false;
 if(s->h.total>100000000){s->h.hit/=2;s->h.total/=2;}
 s->h.hit+=hit;s->h.total+=total;if(s->frames<UINT32_MAX)s->frames++;
 for(unsigned y=0;y<g->h;y++)for(unsigned x=0;x<g->w;x++){uint8_t q[8],id;if(ad_q(s->h,m,x+ox,y+oy,cgb,q,&id)&&!memcmp(q,g->q[y*10+x],cgb?8:4)){ad_mark(s->known,id);int i=ad_seenidx(x+ox,y+oy);if(i>=0)ad_mark(s->seen,i);}}
 return true;
}
static bool ad_consensus(const struct adtrack*t,unsigned n,const struct admem m[3],const struct adtags tags[2],bool cgb,int ax,int ay,int x,int y,uint8_t*tile,uint8_t*attr){
 bool got=false;uint8_t st=0,sa=0;
 for(unsigned k=0;k<n;k++){const struct adtrack*s=&t[k];if(s->frames<3)return false;int xx=x+ax-s->h.x0,yy=y+ay-s->h.y0,i=ad_floor16(xx),j=ad_floor16(yy),seen=ad_seenidx(i,j);
  if((seen<0||!ad_bit(s->seen,seen))&&!ad_proved_cell(s->h,&s->p,tags,i,j))return false;
  uint8_t q[8],id;if(!ad_q(s->h,m,i,j,cgb,q,&id)||!ad_bit(s->known,id))return false;
  unsigned qi=((ad_mod16(yy)&8)?2:0)+((ad_mod16(xx)&8)?1:0);uint8_t tt=cgb?q[qi*2+1]:q[qi],aa=cgb?q[qi*2]:0;
  if(got&&(tt!=st||aa!=sa))return false;st=tt;sa=aa;got=true;
 }
 if(!got)return false;*tile=st;*attr=sa;return true;
}
static bool ad_discover_all(struct adtrack*out,unsigned*n,const struct admem m[3],const struct adtags tags[2],const uint8_t*v,unsigned ctrl,int sx,int sy,bool cgb){
 struct adresult a={0},b={0};unsigned budget=200000;*n=0;bool ok=true;
 for(int fmt=cgb?8:4;fmt>=4&&ok;fmt-=4)for(int x=0;x<2&&ok;x++)for(int y=0;y<2&&ok;y++){struct adgrid g;ad_grid(&g,v,ctrl,sx,sy,fmt,x,y);ok=ad_discover_grid(&a,&g,m,&budget);}
 for(unsigned i=0;i<a.n&&ok;i++){struct adhyp h=a.h[i];h.attr_base=-1;if(cgb&&h.fmt==4){struct adgrid g;ad_grid(&g,v,ctrl,sx,sy,8,h.px,h.py);ok=ad_attrs(&b,h,&g,m,&budget);}else ad_add(&b,h);}
 if(a.overflow||b.overflow||ad_cancel_now())ok=false;
 for(unsigned i=0;i<b.n&&ok;i++){struct adtrack s={.h=b.h[i]};s.h.hit=s.h.total=0;struct adgrid g;ad_grid(&g,v,ctrl,sx,sy,cgb?8:4,s.h.px,s.h.py);if(!ad_track_frame(&s,&g,m,cgb,0,0))continue;int p=ad_provenance(&s.p,s.h,&g,m,tags,cgb);if(p<0)continue;out[(*n)++]=s;}
 return ok&&*n>0&&!ad_cancel_now();
}
#endif
