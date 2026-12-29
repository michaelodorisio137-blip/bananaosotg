#include "test-data-pack.h"
#include <iostream>
using namespace banana::testpack;
int main(int argc,char**argv){
 if(argc==3&&std::string(argv[1])=="--token"){std::cout<<mountToken(argv[2])<<"\n";return 0;}
 if(argc<3||argc>5)return 2;
 Fd in(open(argv[1],O_RDONLY));std::vector<uint8_t>b;
 if(!in||!readBounded(in.n,b,PackBytes+1024))return 3;
 struct stat s;if(stat(argv[2],&s))return 4;
 std::string mode=argc>=4?argv[3]:"";
 std::atomic<bool>stop{mode=="cancel"};auto r=installPack(b,argv[2],mode=="wrongdev"?s.st_dev+1:s.st_dev,stop,mode=="physical"||mode=="mount-id",argc==5?argv[4]:"");std::cout<<r<<"\n";
 return r.compare(0,8,"Verified")==0?0:1;
}
