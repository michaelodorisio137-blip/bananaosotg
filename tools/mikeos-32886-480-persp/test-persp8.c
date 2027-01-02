#include "az-persp8.h"
#include <stdio.h>
#include <assert.h>
#include <string.h>
#include <math.h>
static uint32_t r=120;
static uint32_t next(void){r=r*1664525u+1013904223u;return r;}
static float from(uint32_t v){float x;memcpy(&x,&v,4);return x;}
static int16_t old(float n,float d){
    float q=vrecpes_f32(d);
    q=q*vrecpss_f32(q,d);
    q=q*vrecpss_f32(q,d);
    return (int16_t)vcvts_n_s32_f32(n*q,15);
}
int main(void){
    unsigned tested=0;
    for(unsigned group=0;group<1000000;group++){
        float n[8],d[8];int16_t v[8];
        for(unsigned i=0;i<8;i++){
            if(group&1){n[i]=(int32_t)next();d[i]=(int32_t)next();}
            else{n[i]=from(next());d[i]=from(next());}
            if(group%11==0)d[i]=i&1?0.0f:-0.0f;
            if(group%13==0)n[i]=i&1?INFINITY:-INFINITY;
        }
        az_persp8(v,n,d);
        for(unsigned i=0;i<8;i++){
            int16_t s=old(n[i],d[i]);
            if(s!=v[i]){fprintf(stderr,"Mismatch n=%a d=%a scalar=%d vector=%d\n",n[i],d[i],s,v[i]);return 1;}
            tested++;
        }
    }
    printf("PASS %u scalar/vector perspective interpolations, including edge floating-point inputs\n",tested);
}
