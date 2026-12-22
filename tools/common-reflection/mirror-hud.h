/* SPDX-License-Identifier: GPL-3.0-or-later
 * Same 5x7 table, corner geometry and colors as shipped MichaelAdvance.
 * This draws only on a dirty settings canvas, never into the game buffer.
 */
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
namespace banana_mirror_hud {
static const unsigned char glyphs[36][7]={
 {14,17,17,31,17,17,17},{30,17,17,30,17,17,30},{14,17,16,16,16,17,14},{30,17,17,17,17,17,30},
 {31,16,16,30,16,16,31},{31,16,16,30,16,16,16},{14,17,16,23,17,17,15},{17,17,17,31,17,17,17},
 {14,4,4,4,4,4,14},{7,2,2,2,18,18,12},{17,18,20,24,20,18,17},{16,16,16,16,16,16,31},
 {17,27,21,21,17,17,17},{17,25,21,19,17,17,17},{14,17,17,17,17,17,14},{30,17,17,30,16,16,16},
 {14,17,17,17,21,18,13},{30,17,17,30,20,18,17},{15,16,16,14,1,1,30},{31,4,4,4,4,4,4},
 {17,17,17,17,17,17,14},{17,17,17,17,17,10,4},{17,17,17,21,21,21,10},{17,17,10,4,10,17,17},
 {17,17,10,4,4,4,4},{31,1,2,4,8,16,31},
 {14,17,19,21,25,17,14},{4,12,4,4,4,4,14},{14,17,1,2,4,8,31},{30,1,1,14,1,1,30},
 {2,6,10,18,31,2,2},{31,16,16,30,1,1,30},{14,16,16,30,17,17,14},{31,1,2,4,8,8,8},
 {14,17,17,14,17,17,14},{14,17,17,15,1,1,14}
};
static const unsigned char lower_glyphs[26][7]={
 {0,0,14,1,15,17,15},
 {16,16,22,25,17,17,30},
 {0,0,14,17,16,17,14},
 {1,1,13,19,17,17,15},
 {0,0,14,17,31,16,14},
 {6,9,8,28,8,8,8},
 {0,0,15,17,15,1,14},
 {16,16,22,25,17,17,17},
 {4,0,12,4,4,4,14},
 {2,0,6,2,2,18,12},
 {16,16,18,20,24,20,18},
 {12,4,4,4,4,4,14},
 {0,0,26,21,21,17,17},
 {0,0,22,25,17,17,17},
 {0,0,14,17,17,17,14},
 {0,0,30,17,30,16,16},
 {0,0,15,17,15,1,1},
 {0,0,22,25,16,16,16},
 {0,0,15,16,14,1,30},
 {8,8,28,8,8,9,6},
 {0,0,17,17,17,19,13},
 {0,0,17,17,17,10,4},
 {0,0,17,17,21,21,10},
 {0,0,17,10,4,10,17},
 {0,0,17,17,15,1,14},
 {0,0,31,2,4,8,31}
};
inline constexpr unsigned transparent=0xff00ff, shadows=0x05060d, outline=0x0b1020,
  blue=0x163f73, selected=0x2468ac, glyph=0xfffffe;
inline const unsigned char* bitmap(unsigned char c) {
    return c>='A'&&c<='Z'?glyphs[c-'A']:c>='a'&&c<='z'?lower_glyphs[c-'a']:c>='0'&&c<='9'?glyphs[c-'0'+26]:nullptr;
}
inline int inset(int y,int r) {
    for(int i=0;i<r;++i)if((r-i)*(r-i)+(r-y)*(r-y)<=r*r)return i;
    return r;
}
template<class Fill>
void rounded(Fill fill,int x,int y,int w,int h,int r,unsigned rgb) {
    r=std::min(r,std::min(w,h)/2);
    if(w<=0||h<=0)return;
    fill(x,y+r,w,h-2*r,rgb);
    for(int i=0;i<r;++i){int q=inset(i,r);fill(x+q,y+i,w-2*q,1,rgb);fill(x+q,y+h-i-1,w-2*q,1,rgb);}
}
template<class Fill>
void panel(Fill fill,int x,int y,int w,int h,bool active) {
    rounded(fill,x+2,y+3,w,h,8,shadows);
    rounded(fill,x-1,y-1,w+2,h+2,9,outline);
    rounded(fill,x,y,w,h,8,active?selected:blue);
}
template<class Fill>
void block(Fill fill,int x,int y,int size,int pass,unsigned ink=glyph) {
    if(pass==0)fill(x+2,y+3,size+2,size+2,shadows);
    else if(pass==1)fill(x-1,y-1,size+2,size+2,outline);
    else fill(x,y,size,size,ink);
}
template<class Fill>
void label(Fill fill,const std::string& s,int x,int y,int px) {
    for(int pass=0;pass<3;++pass){
        int dx=x;
        for(unsigned char c:s){
            if(auto b=bitmap(c)) {
                for(int i=0;i<7;++i)for(int j=0;j<5;++j)
                    if(b[i]&(16>>j))block(fill,dx+j*px,y+i*px,px,pass);
            }else if(c=='.'||c==':'){
                block(fill,dx+2*px,y+6*px,px,pass);
                if(c==':')block(fill,dx+2*px,y+2*px,px,pass);
            }else if(c=='-'||c=='/'){
                for(int j=0;j<5;++j)block(fill,dx+j*px,y+(c=='-'?3:5-j)*px,px,pass);
            }
            dx+=6*px;
        }
    }
}
inline unsigned rgba(uint32_t xrgb) {
    const auto v=xrgb&0xffffffu;
    if(v==transparent)return 0;
    const unsigned a=v==glyph?255:v==blue||v==selected?168:v==shadows?160:v==outline?224:200;
    return (a<<24)|((v&255u)<<16)|(v&0xff00u)|((v>>16)&255u);
}
}
