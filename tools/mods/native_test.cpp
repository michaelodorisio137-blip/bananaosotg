#include "native.h"
#include <cassert>
#include <fstream>
#include <filesystem>
int main(){
    using banana::modnative::cartridgeCore;
    const std::string cmd="/usr/libexec/banana/run-retroarch picodrive %ROM%";
    assert(cartridgeCore("megadrive",".md",cmd,"retroarch","")=="picodrive");
    assert(cartridgeCore("megadrive",".gen",cmd,"retroarch","genesis_plus_gx")=="genesis_plus_gx");
    assert(cartridgeCore("megadrive",".md",cmd,"retroarch","custom_unverified").empty());
    assert(cartridgeCore("megadrive",".md",cmd,"auto","").empty());
    assert(cartridgeCore("megadrive",".md",cmd,"bananafront","")=="picodrive");
    assert(cartridgeCore("megadrive",".zip",cmd,"retroarch","").empty());
    assert(cartridgeCore("megadrive",".md",cmd+" ;", "retroarch","").empty());
    assert(cartridgeCore("megadrive",".md","/usr/libexec/banana/run-bananafront picodrive %ROM%","retroarch","").empty());
    assert(cartridgeCore("n64",".md",cmd,"retroarch","").empty());
    char tmp[]="/tmp/mikeos-native-mod-XXXXXX";
    assert(mkdtemp(tmp));
    const std::string state=std::string(tmp)+"/rom-mods";
    assert(banana::modnative::saveKey(state,"test-only"));
    const std::string key=state+"/plaza.key";
    struct stat st{};
    assert(stat(key.c_str(),&st)==0&&(st.st_mode&0777)==0600);
    std::ifstream f(key);
    std::string secret; std::getline(f,secret);assert(secret=="test-only");
    assert(!banana::modnative::saveKey(state,"invalid key"));
    auto result=banana::modnative::request("printf %s "+banana::modnative::quote("{\"rows\":[[12,\"A game\"]]}"));
    for(int i=0;i<100;i++){
        {
            std::lock_guard<std::mutex> l(result->mutex);
            if(result->done){
                assert(result->ok && result->json->get("rows")->arr.size()==1);
                std::filesystem::remove_all(tmp);
                return 0;
            }
        }
        usleep(10000);
    }
    return 1;
}
