#include "azeez-ds-gles-shaders.h"
#include <filesystem>
#include <fstream>
#include <iostream>
int main(int argc,char** argv) {
    if(argc!=2)return 2;
    std::filesystem::create_directories(argv[1]);
    for(int scale=1;scale<=2;scale++)for(unsigned i=0;i<33;i++){
        const auto filename=std::string(argv[1])+"/"+std::to_string(320*scale)+"x"+std::to_string(240*scale)+"-"+std::to_string(i)+".comp";
        std::ofstream out(filename);out<<azgles::source(i,320*scale,240*scale);
        if(!out)return 1;
    }
    for(int scale=1;scale<=2;scale++)for(unsigned i=25;i<33;i++){
        const auto filename=std::string(argv[1])+"/native-"+std::to_string(320*scale)+"x"+std::to_string(240*scale)+"-"+std::to_string(i)+".comp";
        std::ofstream out(filename);out<<azgles::native_source(i,320*scale,240*scale);
        if(!out)return 1;
    }
    std::cout<<"Generated 66 pinned melonDS compute shader candidates and 16 native resolve variants\n";
}
