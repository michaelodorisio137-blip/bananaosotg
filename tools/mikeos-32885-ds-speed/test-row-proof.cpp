#include "AzScene2D.h"
#include <cstdio>
#include <random>
#include <cassert>
#include <array>
using namespace azscene2d;
int main(){
  std::mt19937 rng(32885);
  TileHistory a,b;RowProof proof;
  uint16_t words[33]{};uint64_t mask=0;
  unsigned long long n=0, reused=0;
  for(unsigned f=0;f<100;f++)for(unsigned y=0;y<192;y++){
    unsigned x=(f*3)&511,sy=(f*2)&511,k=((x&7)+255)/8+1;
    bool palette=(f%3)!=0,scene=f%11!=0;
    if(!y && f%9==0){a.reset();b.reset();}
    if(scene){a.prepare(91+(f/12),512,512,x,sy,y==0); b.prepare(91+(f/12),512,512,x,sy,y==0);}
    else if(a.valid){a.reset();b.reset();}
    bool modify=y%8==0 || ((rng()&31)==0) || y==0;
    if(modify){
      mask=0;for(unsigned j=0;j<k;j++){words[j]=rng(); if((rng()&7)!=0)mask|=uint64_t(1)<<j;else words[j]=0;}
    }
    std::array<bool,16384> ref{};
    for(unsigned j=0;j<k;j++)if((mask>>j)&1){
      unsigned t=words[j],key=(t&1023)|(palette?((t>>12)<<10):0);
      ref[key]=true;
      if(scene&&a.valid)a.observe(floor8(a.wx)+int(j),floor8(a.wy+int(y)),words[j]);
    }
    if(!proof.update(words,mask,k,palette))++reused;
    proof.observe(b,floor8(b.wx),floor8(b.wy+int(y)),scene,y==0);
    for(unsigned j=0;j<k;j++){
      unsigned t=words[j],key=(t&1023)|(palette?((t>>12)<<10):0);
      assert(proof.contains(t)==ref[key]); ++n;
    }
    for(unsigned j=0;j<32;j++){
      unsigned t=rng()&65535,key=(t&1023)|(palette?((t>>12)<<10):0);
      assert(proof.contains(t)==ref[key]);++n;
    }
    // Compare every history field, not its padding; include wrap aliases and expiry.
    for(unsigned j=0;j<64*64;j++){
      auto &x=a.cells[j],&z=b.cells[j];
      assert(x.x==z.x&&x.y==z.y&&x.word==z.word&&x.epoch==z.epoch&&x.frame==z.frame);
    }
  }
  printf("PASS %llu exact row evidence queries, 19,200 scanline histories, %llu repeated exact rows\n",n,reused);
}
