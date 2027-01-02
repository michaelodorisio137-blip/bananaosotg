#include "mod-badges.h"
#include <cassert>
#include <iostream>
int main(int argc,char** argv) {
 auto x=banana::modbadge::read(argv[1]);
 assert(x.size()==static_cast<unsigned>(std::atoi(argv[2])));
 for(auto& p:x)std::cout<<p<<"\n";
}
