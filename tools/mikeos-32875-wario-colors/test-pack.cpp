#include "test-data-pack.h"
#include <cassert>
#include <iostream>
#include <filesystem>
using namespace banana::testpack;
int main(int argc,char**argv){
 if(argc!=3)return 2;std::ifstream f(argv[1],std::ios::binary);
 std::vector<uint8_t>b((std::istreambuf_iterator<char>(f)),{});
 SHA sha;std::vector<Verified>members;assert(verifyPack(b,sha,members).empty());assert(members.size()==29);
 std::string root=argv[2];std::filesystem::create_directories(root+"/saves");std::ofstream(root+"/saves/ordinary.sav")<<"unchanged";
 struct stat st;assert(!stat(root.c_str(),&st));std::atomic<bool>stop=false;
 auto msg=installPack(b,root,st.st_dev,stop,false);std::cout<<msg<<"\n";assert(msg.find("2 visual profiles")!=std::string::npos);
 for(const auto&v:members){std::ifstream s(root+"/"+v.m->path,std::ios::binary);std::vector<uint8_t>got((std::istreambuf_iterator<char>(s)),{});assert(got==v.data);}
 std::ifstream p(root+"/saves/ordinary.sav");std::string str;p>>str;assert(str=="unchanged");
 assert(installPack(b,root,st.st_dev,stop,false).find("already installed")!=std::string::npos);
 b[b.size()/2]^=1;assert(!verifyPack(b,sha,members).empty());
 assert(!installPath("banana/visual-packs/v1/gb/../invalid.wcp"));
 assert(!installPath("banana/visual-packs/v1/gb/fake.sh"));
 std::cout<<"PASS exact 29 persistent members, ordinary save untouched, corrupt pack rejected.\n";
}
