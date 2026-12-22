#include "install.h"
#include <iostream>
int main(int argc,char** argv){
    if(argc!=4)return 2;
    try{
        const auto source=azeez::mods::readFile(argv[1]),patch=azeez::mods::readFile(argv[2]);
        azeez::mods::install(argv[1],argv[2],argv[3],azeez::mods::crc(source,source.size()),azeez::mods::crc(patch,patch.size()));
        return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}
}
