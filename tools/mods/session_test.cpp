#include "session.h"
#include <cassert>
#include <filesystem>
using namespace azeez::mods;
int main(){
    char scratch[]="/tmp/mikeos-session-test-XXXXXX";
    assert(mkdtemp(scratch));
    const std::string root=scratch, rom=root+"/game.gba", patch=root+"/mod.ips";
    const Bytes source={0,1,2};
    const Bytes delta={'P','A','T','C','H',0,0,1,0,1,9,'E','O','F'};
    auto put=[](const std::string& path,const Bytes& bytes){
        std::ofstream f(path,std::ios::binary); f.write(reinterpret_cast<const char*>(bytes.data()),bytes.size()); assert(f);
    };
    put(rom,source); put(patch,delta);
    const auto a=crc(source,source.size()),b=crc(delta,delta.size());
    std::string transient;
    {
        Session session(root,rom,patch,a,b); transient=session.rom();
        assert(transient!=rom && std::filesystem::path(transient).filename()=="game.gba");
        assert(readFile(transient)==Bytes({0,9,2}));
        assert(readFile(rom)==source);
    }
    assert(!std::filesystem::exists(transient)&&!std::filesystem::exists(std::filesystem::path(transient).parent_path()));
    bool refused=false;
    try {Session session(root,rom,patch,a^1,b);} catch(const std::runtime_error&) {refused=true;}
    assert(refused && readFile(rom)==source);
    assert(std::distance(std::filesystem::directory_iterator(root),std::filesystem::directory_iterator{})==2);
    std::filesystem::remove_all(root);
}
