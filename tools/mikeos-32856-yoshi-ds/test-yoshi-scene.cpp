#include "AzYoshiScene.h"
#include <cassert>
#include <cstdio>
#include <vector>
using namespace azyoshi;
using B=std::vector<uint8_t>;
void U16(B& v,unsigned n){v.push_back(n);v.push_back(n>>8);}
void U32(B& v,unsigned n){U16(v,n);U16(v,n>>16);}
B chunk(const char* tag,const B& payload){B v(tag,tag+4);U32(v,payload.size());v.insert(v.end(),payload.begin(),payload.end());return v;}
void add(B& v,const B& a){v.insert(v.end(),a.begin(),a.end());}
B lz(const B& raw){B v;U32(v,0x10|(raw.size()<<8));for(size_t i=0;i<raw.size();){v.push_back(0);for(int b=0;b<8&&i<raw.size();++b)v.push_back(raw[i++]);}return v;}
int main(){
 B payload;
 for(unsigned layer:{2,1,3}){
  B info(24);info[0]=96;info[2]=96;info[16]=layer;
  B raw;
  int top=layer==1?6:0,bottom=layer==1?3:0;
  if(top){U16(raw,0xffff);U16(raw,top);U16(raw,bottom);}
  for(int y=top;y<96-bottom;++y)for(int x=0;x<96;++x)U16(raw,1+((x*13+y*31+x*y*7)%1023));
  B scene;add(scene,chunk("INFO",info));add(scene,chunk("MPBZ",lz(raw)));add(payload,chunk("SCEN",scene));
 }
 // The live game may repurpose bytes following its scene chunks.
 add(payload,B(13,0xff));
 B set=chunk("SET\0",payload);
 Scene s;assert(s.load(set.data(),set.size(),0));
 assert(s.map[1].top==6 && s.map[1].bottom==3 && s.map[1].w==96);
 uint16_t cell=42;assert(s.map[1].get(0,2,cell)&&!cell);
 assert(!s.map[1].get(-1,2,cell));assert(!s.map[1].get(96,2,cell));
 const auto& m=s.map[2];uint16_t ring[32][64]{};
 int X=67,Y=40,sx=27,sy=67;
 for(int j=0;j<25;j++)for(int i=0;i<33;i++){
  uint16_t t=0;if(m.get(X+i,Y+j,t))ring[(sy/8+j)&31][(sx/8+i)&63]=convert(2,t);
 }
 // A second test camera with the full native rectangle within the map.
 X=3;Y=40;
 for(int j=0;j<25;j++)for(int i=0;i<33;i++){uint16_t t=0;assert(m.get(X+i,Y+j,t));ring[(sy/8+j)&31][(sx/8+i)&63]=convert(2,t);}
 auto read=[&](unsigned x,unsigned y){return ring[y][x];};
 Camera result=qualify(m,sx,sy,64,32,0x4000,0x1e10,{},read);
 assert(result.valid&&result.x==X*8+3&&result.y==Y*8+3);
 ring[(sy/8+6)&31][(sx/8+6)&63]^=1;
 assert(!qualify(m,sx,sy,64,32,0x4000,0x1e10,result,read).valid);
 assert(s.mapSignature(set.data())==s.stamp);
 set[s.chunkAt[2]+5]^=1;assert(s.mapSignature(set.data())!=s.stamp);
 Scene malformed;assert(!malformed.load(set.data(),8,0));
 B out;assert(!decompress(B{0x10,3,0,0,0x80,0,0}.data(),7,out,64));
 puts("PASS independent synthetic three-plane parsing, trimmed bounds, exact camera proof, mismatch rejection and compressed-source invalidation");
}
