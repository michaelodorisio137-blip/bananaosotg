/* Straight RGBA, GL-row-oriented HUD. Only rebuilt on dirty generation. */
#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_SYNTHESIS_H
static unsigned char ghud[480][640][4],mask[40][640];
static FT_Library glib;
static FT_Face gface;
static int gattempt;
struct gglyph { unsigned char a[40][40]; int w,h,left,top,advance,seen; };
static struct gglyph gc[4][128];
static int gopen(void){
 if(!gattempt){gattempt=1;
 if(!FT_Init_FreeType(&glib)){
 const char *p=getenv("MIKEOS_MENU_FONT");
 if(FT_New_Face(glib,p?p:"/usr/share/banana/banana/fonts/Inter-Medium.ttf",0,&gface)){FT_Done_FreeType(glib);glib=NULL;}
 }}
 return gface!=NULL;
}
static struct gglyph *gg(int scale,unsigned c){
 if(c>=128)c='?'; if(scale<1)scale=1;if(scale>3)scale=3;
 struct gglyph *g=&gc[scale][c];if(g->seen)return g;g->seen=1;
 FT_Set_Pixel_Sizes(gface,0,scale*7+2);
 if(FT_Load_Char(gface,c,FT_LOAD_DEFAULT))return g;
 FT_GlyphSlot_Embolden(gface->glyph);
 if(FT_Render_Glyph(gface->glyph,FT_RENDER_MODE_NORMAL))return g;
 FT_GlyphSlot s=gface->glyph;g->w=s->bitmap.width;g->h=s->bitmap.rows;
 if(g->w>40||g->h>40){g->w=g->h=0;return g;}
 g->left=s->bitmap_left;g->top=s->bitmap_top;g->advance=(s->advance.x+32)>>6;
 for(int y=0;y<g->h;y++)memcpy(g->a[y],s->bitmap.buffer+y*s->bitmap.pitch,g->w);
 return g;
}
static void gp(int x,int y,unsigned rgb,unsigned a){
 if((unsigned)x>=640||(unsigned)y>=480||!a)return;
 unsigned char *p=ghud[479-y][x];unsigned keep=(p[3]*(255-a)+127)/255,oa=a+keep;
 for(int k=0;k<3;k++)p[k]=(((rgb>>(16-k*8))&255)*a+p[k]*keep+oa/2)/oa;
 p[3]=oa;
}
static void gr(int x,int y,int w,int h,unsigned rgb,unsigned a){
 for(int yy=y<0?0:y;yy<y+h&&yy<480;yy++)for(int xx=x<0?0:x;xx<x+w&&xx<640;xx++)gp(xx,yy,rgb,a);
}
static unsigned rainbow(int x,int y){
 static const unsigned char colors[7][3]={{255,48,65},{255,132,18},{255,242,32},{50,255,68},{23,224,255},{68,95,255},{231,43,255}};
 unsigned p=(unsigned)x%252,u=p/36,v=p%36,k;
 unsigned out=0,shine=y<5?20:0;
 for(k=0;k<3;k++){unsigned value=(colors[u][k]*(36-v)+colors[(u+1)%7][k]*v)/36;value=value+shine>255?255:value+shine;out=(out<<8)|value;}return out;
}
static int gt(int x,int y,int scale,const char *str){
 if(!gopen())return 0; memset(mask,0,sizeof mask);
 int pen=x,baseline=scale*7+1;
 for(;*str&&pen<640;str++){struct gglyph *g=gg(scale,(unsigned char)*str);
 for(int yy=0;yy<g->h;yy++)for(int xx=0;xx<g->w;xx++){
 int px=pen+g->left+xx,py=baseline-g->top+yy+4;
 if((unsigned)px<640&&(unsigned)py<40&&g->a[yy][xx]>mask[py][px])mask[py][px]=g->a[yy][xx];}
 pen+=g->advance;}
 int lo=x>4?x-4:0,hi=pen+5<640?pen+5:640;
 for(int yy=1;yy<37;yy++)for(int xx=lo;xx<hi;xx++)if(mask[yy][xx])gp(xx+2,y+yy-1,0,mask[yy][xx]*3/4);
 for(int yy=1;yy<39;yy++)for(int xx=lo;xx<hi;xx++){unsigned a=0;for(int j=-1;j<=1;j++)for(int i=-1;i<=1;i++){int k=xx+i;if(k>=0&&k<640&&mask[yy+j][k]>a)a=mask[yy+j][k];}gp(xx,y+yy-4,0,a);}
 for(int yy=0;yy<40;yy++)for(int xx=lo;xx<hi;xx++)gp(xx,y+yy-4,rainbow(xx,yy),mask[yy][xx]);
 return 1;
}
