#include "test-data-pack.h"
#include <cassert>
#include <iostream>
#include <filesystem>
using namespace banana::testpack;
static std::vector<uint8_t> load(const std::string&path){std::ifstream f(path,std::ios::binary);return {(std::istreambuf_iterator<char>(f)),{}};}
int main(int argc,char**argv){
 if(argc!=4)return 2;auto bytes=load(argv[1]),oldProfile=load(argv[3]);SHA sha;
 std::vector<Verified> members;assert(verifyPack(bytes,sha,members).empty()&&members.size()==29);
 std::string root=argv[2],profile="banana/visual-packs/v1/gb/wl3-b625ed03e7553cc29ebc4203d919838312fc9f9f85915f5d2eddfe14aec77406.wcp";
 std::filesystem::create_directories(root+"/saves");
 std::filesystem::create_directories(root+"/banana/visual-packs/v1/gb");
 {std::ofstream f(root+"/"+profile,std::ios::binary);assert(sha.hash(oldProfile)=="2224dfa4e5c57d880ad7b69601498e3a41399a747df444b1002d9bd45998f4e1");f.write((const char*)oldProfile.data(),oldProfile.size());}
 std::ofstream(root+"/saves/ordinary.sav")<<"unchanged";
 struct stat st;assert(!stat(root.c_str(),&st));std::atomic<bool>stop=false;
 auto msg=installPack(bytes,root,st.st_dev,stop,false);std::cout<<msg<<"\n";assert(msg.find("2 visual profiles")!=std::string::npos);
 for(const auto&v:members)assert(load(root+"/"+v.m->path)==v.data);
 auto upgraded=load(root+"/"+profile);assert(upgraded.size()==39128&&upgraded!=oldProfile);
 std::ifstream p(root+"/saves/ordinary.sav");std::string str;p>>str;assert(str=="unchanged");
 assert(installPack(bytes,root,st.st_dev,stop,false).find("already installed")!=std::string::npos);
 {std::ofstream f(root+"/"+profile,std::ios::binary);f<<"user profile";}
 assert(installPack(bytes,root,st.st_dev,stop,false).find("nothing overwritten")!=std::string::npos);
 assert(load(root+"/"+profile)==std::vector<uint8_t>({'u','s','e','r',' ','p','r','o','f','i','l','e'}));
 bytes[bytes.size()/2]^=1;assert(!verifyPack(bytes,sha,members).empty());
 std::cout<<"PASS exact 29 persistent members, authorized 28.75 WL3 profile upgrade, corrupt/custom refusal and ordinary save unchanged.\n";
}
