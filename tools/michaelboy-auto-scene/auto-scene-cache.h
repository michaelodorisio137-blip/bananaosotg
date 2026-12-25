#ifndef MICHAELBOY_AUTO_SCENE_CACHE_H
#define MICHAELBOY_AUTO_SCENE_CACHE_H
struct adcachecell{uint8_t tile,attr,ok;};
struct adcache{struct adcachecell q[31][41];int tx,ty;uint8_t sx,sy,lcdc;bool cgb,ready;uint32_t epoch;};
static int ad_floor8(int n){return n>=0?n/8:-((-n+7)/8);}
static void ad_cached(struct adcache*c,const struct adtrack*t,unsigned n,const struct admem m[3],const struct adtags tags[2],bool cgb,int ax,int ay,uint8_t sx,uint8_t sy,uint8_t lcdc,uint32_t epoch){
 c->ready=false;if(!n||n>8)return;memset(c->q,0,sizeof c->q);c->sx=sx;c->sy=sy;c->lcdc=lcdc;c->cgb=cgb;c->epoch=epoch;c->tx=ad_floor8((int)sx-80);c->ty=ad_floor8((int)sy-48);
 for(int j=0;j<31;j++)for(int i=0;i<41;i++){int x=(c->tx+i)*8-sx,y=(c->ty+j)*8-sy;if(x>=0&&x+8<=160&&y>=0&&y+8<=144)continue;struct adcachecell*p=&c->q[j][i];p->ok=ad_consensus(t,n,m,tags,cgb,ax,ay,x,y,&p->tile,&p->attr);}c->ready=true;
}
static bool ad_cached_q(const struct adcache*c,uint32_t epoch,uint8_t sx,uint8_t sy,uint8_t lcdc,bool cgb,int x,int y,uint8_t*t,uint8_t*a){
 if(!c->ready||c->epoch!=epoch||c->sx!=sx||c->sy!=sy||c->lcdc!=lcdc||c->cgb!=cgb)return false;int i=ad_floor8(x+sx)-c->tx,j=ad_floor8(y+sy)-c->ty;if(i<0||i>=41||j<0||j>=31||!c->q[j][i].ok)return false;*t=c->q[j][i].tile;*a=c->q[j][i].attr;return true;
}
static bool ad_write_hits(const struct adtrack*t,unsigned n,unsigned region,unsigned off){
 for(unsigned i=0;i<n;i++){struct adhyp h=t[i].h;const struct adprov*p=&t[i].p;if(region==h.mr&&(!p->valid||(off>=(unsigned)p->base&&off<=(unsigned)p->last)))return true;if(region==h.tr&&off>=(unsigned)h.base&&off<(unsigned)h.base+256*h.fmt)return true;if(h.attr_base>=0&&region==h.attr_reg&&off>=(unsigned)h.attr_base&&off<(unsigned)h.attr_base+1024)return true;}return false;
}
#endif
