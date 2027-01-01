#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "../third_party/stb_image_write.h"
#include "library.h"
#include <cassert>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <unistd.h>
using namespace banana;
namespace fs=std::filesystem;
int main(int argc,char**argv){
 assert(argc==2);char name[]="/tmp/rgds-retired-XXXXXX";assert(mkdtemp(name));
 fs::path root(name),roms=root/"roms",data=root/"data";fs::create_directories(data);
 const char* retired[]={"magazines","museum","bshare","rocknixdsstore","ourappstore","storeapps","azdesktop_archive","azdesktop_editor","azdesktop_files","azdesktop_firefox","azdesktop_instagram","instagram"};
 std::ofstream conf(root/"systems.conf");
 for(auto id:retired){
  conf<<"["<<id<<"]\nname = Old "<<id<<"\nfolder = "<<id<<"\next = rom\nrun = /bin/true %ROM%\nalways = yes\n";
  fs::create_directories(roms/id);std::ofstream(roms/id/"User-owned.rom").put(0);
 }
 conf<<"[nds]\nname = MichaelDS\nfolder = nds\next = nds\nrun = /usr/libexec/banana/run-nds %ROM%\nalways = yes\n"
       "[gba]\nname = Game Boy Advance\nfolder = gba\next = gba\nrun = /bin/true %ROM%\nalways = yes\n"
       "[custom-test]\nname = Custom\nfolder = custom-test\next = rom\nrun = /bin/true %ROM%\nalways = yes\n";
 conf.close();
 fs::create_directories(roms/"nds");std::ofstream(roms/"nds"/"Synthetic.nds").put(0);
 fs::create_directories(roms/"gba");std::ofstream(roms/"gba"/"Synthetic.gba").put(0);
 fs::create_directories(roms/"custom-test");std::ofstream(roms/"custom-test"/"Synthetic.rom").put(0);
 Library lib((root/"systems.conf").string(),roms.string(),data.string(),argv[1]);lib.scan();
 auto find=[&](const std::string& id){for(int i=0;i<lib.systemCount();i++)if(lib.shelf(i).def.id==id)return i;return -1;};
 for(auto id:retired){assert(find(id)<0);assert(fs::exists(roms/id/"User-owned.rom"));}
 for(auto id:{"nds","gba","custom-test"})assert(find(id)>=0);
 fs::remove_all(root);std::cout<<"PASS all 12 retired shelves excluded from actual Library; DS, GBA and custom shelf remain, user files untouched\n";
}
