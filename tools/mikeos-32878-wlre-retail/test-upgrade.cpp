#include "test-data-pack.h"
#include <cassert>
#include <iostream>
#include <filesystem>
using namespace banana::testpack;
static std::vector<uint8_t> load(const std::string&p){std::ifstream f(p,std::ios::binary);return {(std::istreambuf_iterator<char>(f)),{}};}
static void save(const std::string&p,const std::vector<uint8_t>&b){std::ofstream f(p,std::ios::binary);f.write((const char*)b.data(),b.size());}
int main(int argc,char**argv){
 assert(argc==5);auto bytes=load(argv[1]);SHA sha;
 std::vector<Verified> members;assert(verifyPack(bytes,sha,members).empty()&&members.size()==29);
 std::string root=argv[2];std::atomic<bool>stop=false;
 std::vector<std::string> ps;
 for(const auto&v:members)if(std::string(v.m->path).find("/visual-packs/")!=std::string::npos)ps.push_back(v.m->path);
 assert(ps.size()==2);
 for(int j=0;j<3;j++){
  std::string r=root+"/"+std::to_string(j);std::filesystem::create_directories(r+"/saves");std::filesystem::create_directories(r+"/banana/visual-packs/v1/gb");std::ofstream(r+"/saves/ordinary.sav")<<"unchanged";
  for(const auto&p:ps){std::string base=p.substr(p.rfind('/')+1);auto b=load(std::string(argv[j==0?3:4])+"/"+base);assert(!b.empty());save(r+"/"+p,b);}
  if(j==2)std::ofstream(r+"/"+ps[1])<<"custom";
  struct stat st;assert(!stat(r.c_str(),&st));auto msg=installPack(bytes,r,st.st_dev,stop,false);std::cout<<msg<<"\n";
  if(j==2){assert(msg.find("nothing overwritten")!=std::string::npos);assert(load(r+"/"+ps[1])==std::vector<uint8_t>({'c','u','s','t','o','m'}));}
  else{
   assert(msg.find("2 visual profiles")!=std::string::npos);
   for(const auto&v:members)assert(load(r+"/"+v.m->path)==v.data);
   assert(installPack(bytes,r,st.st_dev,stop,false).find("already installed")!=std::string::npos);
  }
  std::ifstream p(r+"/saves/ordinary.sav");std::string s;p>>s;assert(s=="unchanged");
 }
 bytes[bytes.size()/2]^=1;assert(!verifyPack(bytes,sha,members).empty());std::cout<<"PASS 28.75 and 28.77 upgrade, unknown refused, ordinary saves preserved.\n";
}
