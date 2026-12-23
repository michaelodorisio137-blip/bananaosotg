/* GameMan static cached, alpha-aware Inter label raster. No work in video shader. */
#ifndef GAMEMAN_HUD_FONT_H
#define GAMEMAN_HUD_FONT_H
#include <ft2build.h>
#include FT_FREETYPE_H
#include <stdint.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
enum { HUD_LABELS=32, HUD_LABEL_W=320, HUD_LABEL_H=36 };
struct hud_label { char text[40]; int w,h; uint8_t rgba[HUD_LABEL_W*HUD_LABEL_H*4]; };
struct hud_font { FT_Library lib; FT_Face face; unsigned count; struct hud_label *labels; };
/* Straight-alpha src-over, preserving RGB even on fully transparent canvas. */
static void hud_over(uint8_t *dst,uint8_t r,uint8_t g,uint8_t b,unsigned a){
 if(!a)return;
 unsigned da=dst[3], back=(da*(255-a)+127)/255, oa=a+back;
 dst[0]=(uint8_t)((r*a+dst[0]*back+oa/2)/oa);
 dst[1]=(uint8_t)((g*a+dst[1]*back+oa/2)/oa);
 dst[2]=(uint8_t)((b*a+dst[2]*back+oa/2)/oa);
 dst[3]=(uint8_t)oa;
}
static void hud_font_close(struct hud_font *f){
 if(f->face)FT_Done_Face(f->face);if(f->lib)FT_Done_FreeType(f->lib);free(f->labels);memset(f,0,sizeof(*f));
}
static bool hud_font_open(struct hud_font*f,const char*path){
 if(FT_Init_FreeType(&f->lib)||FT_New_Face(f->lib,path,0,&f->face)||
    FT_Set_Pixel_Sizes(f->face,0,20)) {hud_font_close(f);return false;}
 f->labels=calloc(HUD_LABELS,sizeof(*f->labels));if(!f->labels){hud_font_close(f);return false;}return true;
}
static void hud_rainbow(int x,int width,int y,unsigned *r,unsigned *g,unsigned *b){
 /* Full-spectrum hue across each label. A modest highlight on upper stroke. */
 const unsigned stops[][3]={{255,20,25},{255,130,0},{250,255,20},{20,255,70},{0,210,255},{15,35,255},{140,35,255},{255,20,25}};
 unsigned phase=(unsigned)x*1792u/(unsigned)(width?width:1);if(phase>1791)phase=1791;
 unsigned k=phase>>8,t=phase&255, c[3];
 for(int i=0;i<3;i++){
  c[i]=(stops[k][i]*(256-t)+stops[k+1][i]*t+128)>>8;
  if(y<12)c[i]+=((255-c[i])*(12-y)+60)/120;
 }
 *r=c[0];*g=c[1];*b=c[2];
}
static struct hud_label* hud_label_get(struct hud_font*f,const char*text){
 if(!f->labels)return NULL;
 for(unsigned i=0;i<f->count;i++)if(!strcmp(f->labels[i].text,text))return &f->labels[i];
 if(f->count==HUD_LABELS||strlen(text)>=sizeof(f->labels[0].text))return NULL;
 struct hud_label *l=&f->labels[f->count];uint8_t mask[HUD_LABEL_W*HUD_LABEL_H]={0};
 int pen=3,base=22;
 for(const unsigned char *s=(const unsigned char*)text;*s;s++){
  if(FT_Load_Char(f->face,*s,FT_LOAD_RENDER|FT_LOAD_TARGET_NORMAL))continue;
  FT_GlyphSlot g=f->face->glyph;FT_Bitmap *bm=&g->bitmap;
  if(bm->pixel_mode==FT_PIXEL_MODE_GRAY)for(unsigned yy=0;yy<bm->rows;yy++)for(unsigned xx=0;xx<bm->width;xx++){
   int x=pen+g->bitmap_left+(int)xx,y=base-g->bitmap_top+(int)yy;
   if(x<0||x>=HUD_LABEL_W||y<0||y>=HUD_LABEL_H)continue;
   unsigned a=bm->buffer[bm->pitch>=0?(int)yy*bm->pitch+(int)xx:((int)bm->rows-1-(int)yy)*(-bm->pitch)+(int)xx];
   uint8_t *d=&mask[y*HUD_LABEL_W+x];if(a>*d)*d=(uint8_t)a;
  }
  pen+=(int)(g->advance.x>>6);
 }
 l->w=pen+5;if(l->w>HUD_LABEL_W)l->w=HUD_LABEL_W;l->h=HUD_LABEL_H;
 for(int y=0;y<l->h;y++)for(int x=0;x<l->w;x++){
   unsigned a=mask[y*HUD_LABEL_W+x], outline=0, shadow=0;
   for(int dy=-1;dy<=1;dy++)for(int dx=-1;dx<=1;dx++){
    int xx=x+dx,yy=y+dy;
    if(xx>=0&&xx<HUD_LABEL_W&&yy>=0&&yy<HUD_LABEL_H){unsigned q=mask[yy*HUD_LABEL_W+xx];if(q>outline)outline=q;}
    xx-=2;yy-=3;
    if(xx>=0&&xx<HUD_LABEL_W&&yy>=0&&yy<HUD_LABEL_H){unsigned q=mask[yy*HUD_LABEL_W+xx];if(q>shadow)shadow=q;}
   }
   uint8_t *d=l->rgba+4*(y*l->w+x);hud_over(d,0,0,0,shadow*200/255);hud_over(d,0,0,0,outline*245/255);
   unsigned r,g,b;hud_rainbow(x,l->w,y,&r,&g,&b);hud_over(d,(uint8_t)r,(uint8_t)g,(uint8_t)b,a);
 }
 strcpy(l->text,text);f->count++;return l;
}
static void hud_label_blit(uint8_t *ui,int stride,int height,int x,int y,const struct hud_label *l){
 for(int yy=0;yy<l->h;yy++)for(int xx=0;xx<l->w;xx++){
   int dx=x+xx,dy=y+yy;if(dx<0||dy<0||dx>=stride||dy>=height)continue;
   const uint8_t *s=l->rgba+4*(yy*l->w+xx);hud_over(ui+4*(dy*stride+dx),s[0],s[1],s[2],s[3]);
 }
}
#endif
