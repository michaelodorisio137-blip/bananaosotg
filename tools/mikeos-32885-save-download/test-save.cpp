#include "test-data-pack.h"
#include <iostream>
int main(int ac,char**av){
 using namespace banana::testpack;
 if(ac!=6)return 2;
 std::string root=av[5]; struct stat st;if(stat(root.c_str(),&st))return 3;
 DownloadedSelection s;if(!lookupSave(av[1],av[2],s,av[3])){std::cout<<"No compatible save available.\n";return 4;}
 std::atomic<bool> stop{false};std::atomic<unsigned> progress{0};Transfer t{{},&stop,&progress};
 auto result=downloadGameSave(s,root,st.st_dev,t,false,"",av[4]);
 std::cout<<result<<"\n";return result.rfind("Verified:",0)==0?0:5;
}