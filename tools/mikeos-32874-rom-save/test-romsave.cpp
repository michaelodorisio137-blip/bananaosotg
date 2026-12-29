#include "test-data-pack.h"
#include <iostream>
using namespace banana::testpack;
int main(int argc,char**argv){
 if(argc==3&&std::string(argv[1])=="identify"){
  SHA sha;std::atomic<bool>stop{false};auto h=identifyRom(argv[2],sha,stop);
  std::cout<<h<<"\n";return h.empty()?1:0;
 }
 if(argc==3&&std::string(argv[1])=="match"){
  auto s=findSave(argv[2]);if(!s)return 1;std::cout<<s<<"\n";return 0;
 }
 if(argc!=4)return 2;
 Fd in(open(argv[1],O_RDONLY));std::vector<uint8_t>b;
 if(!in||!readBounded(in.n,b,PackBytes+1024))return 3;
 struct stat s;if(stat(argv[2],&s))return 4;
 std::atomic<bool>stop{false};auto result=installPack(b,argv[2],s.st_dev,stop,false,"",argv[3]);
 std::cout<<result<<"\n";return result.compare(0,8,"Verified")==0?0:1;
}
