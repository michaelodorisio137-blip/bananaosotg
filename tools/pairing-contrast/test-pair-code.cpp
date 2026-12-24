#include "pair-code.h"
#include <cassert>
#include <set>
#include <array>
#include <fstream>
int main() {
 std::set<std::array<int,7>> uniq;
 for(int i=0;i<64;++i){std::array<int,7> a{};for(int r=0;r<7;++r)a[r]=mikeos_pairing::rows[i][r];assert(uniq.insert(a).second);}
 bool used=false;
 assert(!mikeos_pairing::paint("short",0,0,[&](int,int,int,int,bool){used=true;}));
 assert(!used);
 std::array<unsigned char,552*52> image{};
 assert(mikeos_pairing::paint("Il1Oo0Ss5-_ABCDabcdXYZ",0,0,[&](int x,int y,int w,int h,bool ink){
  assert(x>=0&&y>=0&&x+w<=552&&y+h<=52);
  for(int j=y;j<y+h;++j)for(int i=x;i<x+w;++i)image[j*552+i]=ink?255:0;
 }));
 std::ofstream f("pair-code.pgm",std::ios::binary); f<<"P5\n552 52\n255\n";f.write(reinterpret_cast<char*>(image.data()),image.size());
}
