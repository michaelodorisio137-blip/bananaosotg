#include "az-cpad.h"
#include <cassert>
#include <cstdio>
#include <limits>
using namespace bananads::azcpad;
static Axes input(int x,int y,float outer) {return axes(normalize(x,0,2000),normalize(y,-500,500),outer);}
int main(){
    assert(input(1000,0,internal_left_outer).x==0);
    assert(input(1000,0,internal_left_outer).y==0);
    // Left only physically reaches 85%, right reaches advertised maximum.
    assert(input(150,0,internal_left_outer).x==-105);
    assert(input(2000,0,internal_left_outer).x==105);
    assert(input(150,0,1.f).x==-87); // old shortened throw
    assert(input(1000,-425,internal_left_outer).y==105);
    assert(input(1000,500,internal_left_outer).y==-105);
    assert(input(1139,0,internal_left_outer).x==0);
    assert(input(861,0,internal_left_outer).x==0);
    assert(input(1200,0,internal_left_outer).x>0);
    assert(input(800,0,internal_left_outer).x==-input(1200,0,internal_left_outer).x);
    auto diag=input(400,-300,internal_left_outer);
    assert(diag.x==-74 && diag.y==74);
    int prev=0;for(int x=1000;x<=2000;x++) {
        int v=input(x,0,internal_left_outer).x;
        assert(v>=prev&&v<=105);
        assert(input(2000-x,0,internal_left_outer).x==-v);
        prev=v;
    }
    assert(stick_directions(570,0,2000,0,-500,500,internal_left_outer)==West);
    assert(stick_directions(1430,0,2000,0,-500,500,internal_left_outer)==East);
    assert(stick_directions(1000,0,2000,-220,-500,500,internal_left_outer)==North);
    assert(stick_directions(1000,0,2000,220,-500,500,internal_left_outer)==South);
    assert(stick_directions(400,0,2000,-300,-500,500,internal_left_outer)==(West|North));
    assert(stick_directions(1000,0,2000,0,-500,500,internal_left_outer)==0);
    assert(stick_directions(570,0,2000,0,-500,500,1.f)==0);
    assert(outer_radius(std::numeric_limits<float>::quiet_NaN())==1.f);
    assert(normalize(4,5,5)==0);
    unsigned w16=0,w32=0,n16=0,n32=0;
    write(Packed,input(150,0,internal_left_outer),{105,0},[&](unsigned a,unsigned v){assert(a==address);w16=v;++n16;},[&](unsigned a,unsigned v){assert(a==address+4);w32=v;++n32;});
    assert(w16==151 && w32==(105u<<8) && n16==1 && n32==1);
    // CPAD mode/swap still routes the physical left and right correctly.
    auto reader=[](bool right){return right?Axes{7,-8}:Axes{-105,0};};
    assert(sample(Packed,false,reader).primary.x==-105);
    assert(sample(Packed,true,reader).nub.x==-105);
    assert(sample(Off,false,reader).primary.x==0);
    puts("PASS internal left short throw reaches +/-105, range and diagonal symmetry, neutral deadzone, unchanged external/right, guest CPAD write");
}
