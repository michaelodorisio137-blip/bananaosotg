#include "classic-layer-session.h"
#include <cassert>
#include <filesystem>
#include <fstream>
#include <iostream>
using namespace classic_layer;
static void bytes(const std::string& p,const void* s,size_t n){
    int fd=open(p.c_str(),O_CREAT|O_EXCL|O_WRONLY,0600);
    assert(fd>=0&&write(fd,s,n)==(ssize_t)n&&close(fd)==0);
}
static void setup(const std::string& dir,unsigned k,unsigned n,unsigned c,unsigned d,unsigned v,const std::string& hash){
    assert(mkdir(dir.c_str(),0700)==0);
    State value{MAGIC,VERSION,k,v};uint32_t ack[2]={MAGIC,k};
    std::string meta=std::to_string(k)+" "+std::to_string(n)+" "+std::to_string(c)+" "+std::to_string(d)+" "+hash+"\n";
    bytes(dir+"/ready",ack,sizeof ack);bytes(dir+"/control",&value,sizeof value);bytes(dir+"/meta",meta.data(),meta.size());
}
int main(){
    char base[]="/tmp/auto-layer-test.XXXXXX";assert(mkdtemp(base));
    std::string b=base,profiles=b+"/profiles",hash(64,'a');assert(mkdir(profiles.c_str(),0700)==0);
    setup(b+"/new",1,2,3,11,11,hash);
    {
        Panel p;p.begin(b+"/new",profiles);assert(p.poll(0)&&p.ready()&&p.automatic(0)&&!p.automatic(1));
        assert(p.mode(0)==3&&p.mode(1)==2);
        assert(p.choose(0,2)&&p.mode(0)==2);
        assert(!p.choose(1,3)&&p.mode(1)==2);
        assert(p.choose(0,3)&&p.mode(0)==3);
        assert(p.choose(0,0)&&p.mode(0)==0);
        assert(p.reset()&&p.mode(0)==3&&p.mode(1)==2);
    }
    State state{};
    assert(secureRead(profiles+"/1-"+hash+".profile",&state,sizeof state));
    assert(state.value==11);
    // Legacy explicit profile is not reinterpreted as Auto Clean.
    setup(b+"/old",1,2,3,11,10,hash);
    Panel old;old.begin(b+"/old",profiles);assert(old.poll(0)&&old.mode(0)==2);
    setup(b+"/other",2,5,3,0x15a,0x15a,std::string(64,'b'));
    Panel other;other.begin(b+"/other",profiles);assert(other.poll(0)&&!other.automatic(0));
    assert(!other.choose(0,3)&&other.mode(0)==2);
    setup(b+"/invalid",2,5,3,0x15a,0x15b,std::string(64,'c'));
    Panel invalid;invalid.begin(b+"/invalid",profiles);assert(!invalid.poll(0)&&!invalid.ready());
    std::filesystem::remove_all(b);
    std::cout<<"PASS new automatic default, manual legacy mode, unrelated cores reject reserved mode, atomic persistence\n";
}
