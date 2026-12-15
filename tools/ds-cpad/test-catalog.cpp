#include "catalog.h"
#include <cassert>
#include <iostream>
int main(int argc,char** av) {
    if(argc!=3) return 2;
    std::string key;
    const auto v=azcatalog::load(av[1],av[2],key);
    if(v.empty()) return 1;
    for(const auto& e:v) assert(e.words.size()>=2 && e.words.size()%2==0);
    std::cout<<key<<": "<<v.size()<<"\n";
}
