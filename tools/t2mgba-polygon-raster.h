/* Reference polygon raster for verified game adapters. No guessed guest ABI.
 * Coordinates are projected original-LCD pixels; expansion keeps the projection
 * centered at (120,80) and extends clipping, not the scene's scale.
 * inv_w and u_over_w/v_over_w carry perspective-correct texture data.
 * This CPU reference is for correctness tests, not a measured GPU speed path. */
#ifndef AZ_POLYGON_RASTER_H
#define AZ_POLYGON_RASTER_H
#include <stdint.h>
#include <stdlib.h>
#include <stdio.h>
#include <math.h>
typedef struct {float x,y,inv_w,u_over_w,v_over_w;} AzVertex;
typedef struct {const uint32_t* rgba;int w,h;} AzTexture;
typedef struct {uint32_t* rgba;float* depth;int w,h,scale,primary;} AzTarget;
static float azEdge(AzVertex a,AzVertex b,float x,float y){return (b.x-a.x)*(y-a.y)-(b.y-a.y)*(x-a.x);}
static uint32_t azTexel(AzTexture t,int x,int y){
    x%=t.w;y%=t.h;if(x<0)x+=t.w;if(y<0)y+=t.h;return t.rgba[y*t.w+x];
}
static uint32_t azPolySample(AzTexture t,float u,float v,int bilinear){
    if(!t.rgba||t.w<=0||t.h<=0)return 0xFFFFFFFFu;
    int x=(int)floorf(u),y=(int)floorf(v);
    uint32_t a=azTexel(t,x,y);if(!bilinear)return a;
    uint32_t b=azTexel(t,x+1,y),c=azTexel(t,x,y+1),d=azTexel(t,x+1,y+1),out=0;
    float fx=u-x,fy=v-y;
    for(int shift=0;shift<32;shift+=8){
        float z=((a>>shift)&255)*(1-fx)*(1-fy)+((b>>shift)&255)*fx*(1-fy)+((c>>shift)&255)*(1-fx)*fy+((d>>shift)&255)*fx*fy;
        out|=((uint32_t)(z+0.5f)&255)<<shift;
    }return out;
}
static void azPolyTriangle(AzTarget t,AzVertex a,AzVertex b,AzVertex c,AzTexture tex,int bilinear){
    if(!t.rgba||!t.depth||(t.scale!=1&&t.scale!=2)||t.w!=320*t.scale||
        (t.h!=240*t.scale&&t.h!=480*t.scale)||t.primary<0||t.primary>=(t.h/(240*t.scale)))return;
    if(!isfinite(a.x)||!isfinite(a.y)||!isfinite(b.x)||!isfinite(b.y)||!isfinite(c.x)||!isfinite(c.y)||
        !(a.inv_w>0&&b.inv_w>0&&c.inv_w>0))return; // requires adapter near-plane clipping
    float area=azEdge(a,b,c.x,c.y);if(fabsf(area)<1e-8f||!isfinite(area))return;
    float oy=40+240*t.primary;
    float loX=fminf(a.x,fminf(b.x,c.x)),hiX=fmaxf(a.x,fmaxf(b.x,c.x));
    float loY=fminf(a.y,fminf(b.y,c.y)),hiY=fmaxf(a.y,fmaxf(b.y,c.y));
    int x0=(int)fminf(t.w,fmaxf(0,floorf((loX+40)*t.scale))),x1=(int)fmaxf(0,fminf(t.w,ceilf((hiX+40)*t.scale)));
    int y0=(int)fminf(t.h,fmaxf(0,floorf((loY+oy)*t.scale))),y1=(int)fmaxf(0,fminf(t.h,ceilf((hiY+oy)*t.scale)));
    for(int y=y0;y<y1;y++)for(int x=x0;x<x1;x++){
        float px=(x+0.5f)/t.scale-40,py=(y+0.5f)/t.scale-oy;
        float w0=azEdge(b,c,px,py)/area,w1=azEdge(c,a,px,py)/area,w2=1-w0-w1;
        if(w0<0||w1<0||w2<0)continue;
        float z=w0*a.inv_w+w1*b.inv_w+w2*c.inv_w;int p=y*t.w+x;
        if(!(z>t.depth[p]))continue;
        float u=(w0*a.u_over_w+w1*b.u_over_w+w2*c.u_over_w)/z,v=(w0*a.v_over_w+w1*b.v_over_w+w2*c.v_over_w)/z;
        if(!isfinite(u)||!isfinite(v)||fabsf(u)>1000000||fabsf(v)>1000000)continue;
        uint32_t rgba=azPolySample(tex,u,v,bilinear);if((rgba>>24)==0)continue;
        t.depth[p]=z;t.rgba[p]=rgba;
    }
}
static int azPolygonSelfTest(void){
    uint32_t pix[4]={0xFF000000,0xFF0000FF,0xFF00FF00,0xFFFF0000};AzTexture tex={pix,2,2};
    if(azPolySample(tex,0.5f,0.5f,0)!=pix[0]||azPolySample(tex,0.5f,0.5f,1)!=0xFF404040)return 1;
    for(int scale=1;scale<=2;scale++)for(int dual=0;dual<=1;dual++)for(int primary=0;primary<=dual;primary++){
        AzTarget t={0};t.w=320*scale;t.h=240*(1+dual)*scale;t.scale=scale;t.primary=primary;
        size_t n=(size_t)t.w*t.h;t.rgba=calloc(n,sizeof(*t.rgba));t.depth=calloc(n,sizeof(*t.depth));
        if(!t.rgba||!t.depth){free(t.rgba);free(t.depth);return 2;}
        AzVertex a={-39,-39,1,0,0},b={280,-39,1,1,0},c={-39,280,1,0,1};
        azPolyTriangle(t,a,b,c,tex,1);
        int p=(240*primary+1)*scale*t.w+scale;
        int original=(240*primary+80)*scale*t.w+80*scale;
        if(!t.rgba[p]||!t.rgba[original]){free(t.rgba);free(t.depth);return 3;}
        uint32_t before=t.rgba[original];a.inv_w=b.inv_w=c.inv_w=0.5f;
        azPolyTriangle(t,a,b,c,tex,0);if(t.rgba[original]!=before){free(t.rgba);free(t.depth);return 4;}
        free(t.rgba);free(t.depth);
    }
    puts("PASS: projected polygon reference 320x240/640x480, dual-panel anchors, exterior coverage, depth and bilinear");return 0;
}
#endif
