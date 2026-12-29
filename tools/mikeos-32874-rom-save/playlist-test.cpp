#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "../third_party/stb_image_write.h"
#include "library.h"
#include "viewport-test-playlist.h"
#include "color-hack-playlist.h"
#include <cassert>
#include <fstream>
#include <filesystem>
#include <iostream>
#include <cstdlib>
#include <unistd.h>
using namespace banana;
namespace fs=std::filesystem;
int main(int argc,char**argv){
    assert(argc==2);
    char name[]="/tmp/viewport-playlist-XXXXXX";assert(mkdtemp(name));
    fs::path root(name),roms=root/"roms",data=root/"data";fs::create_directories(data);
    auto touch=[&](const std::string& sys,const std::string& file){fs::create_directories(roms/sys);std::ofstream(roms/sys/file).put('\0');};
    std::ofstream conf(root/"systems.conf");
    conf<<"[gb]\nname = Game Boy\nfolder = gb\next = gb zip\nrun = /bin/true %ROM%\n"
          "[gbc]\nname = Game Boy Color\nfolder = gbc\next = gbc zip\nrun = /bin/true %ROM%\n"
          "[gba]\nname = Game Boy Advance\nfolder = gba\next = gba zip\nrun = /bin/true %ROM%\n"
          "[nes]\nname = NES\nfolder = nes\next = nes zip\nrun = /bin/true %ROM%\n";conf.close();
    touch("gba","Wario Land 4 (USA).gba");touch("gb","Super Mario Land (World).gb");touch("gbc","Super Mario Land 2 DX.zip");
    touch("gba","Super Mario Advance (USA).gba");touch("gba","Super Mario Advance 4 - Super Mario Bros. 3 (USA).gba");
    touch("gba","Sonic the Hedgehog - Genesis (USA).gba");touch("gbc","Wario Land II (USA, Europe).gbc");touch("gba","Pokemon Emerald.gba");touch("nes","Super Mario Land.nes");
    touch("gbc","Link's Awakening DX.gbc");touch("gba","Pokemon Emerald (Color Hack Palette).gba");touch("gb","Metroid II (Color Hack DX).gb");
    Library lib((root/"systems.conf").string(),roms.string(),data.string(),argv[1]);lib.scan();
    auto find=[&](const char* id){for(int i=0;i<lib.systemCount();i++)if(lib.shelf(i).def.id==id)return i;return -1;};
    auto test=[&](int idx){
        assert(idx>=0);assert(lib.shelf(idx).viewportTest&&lib.shelf(idx).favorites);lib.openLibrary(idx);assert(lib.gameCount()==8);assert(lib.genres().empty());
        const char* expected[]={"gbc/Wario Land II (USA, Europe).gbc","gbc/Super Mario Land 2 DX.zip","gba/Wario Land 4 (USA).gba","gba/Super Mario Advance 4 - Super Mario Bros. 3 (USA).gba","gb/Super Mario Land (World).gb","gb/Metroid II (Color Hack DX).gb","gba/Super Mario Advance (USA).gba","gba/Sonic the Hedgehog - Genesis (USA).gba"};
        for(int i=0;i<8;i++){assert(lib.gameKey(i)==expected[i]);auto k=lib.systemOf(i).id;assert(std::string(expected[i]).rfind(k+"/",0)==0);}
        assert(lib.game(0).sub.find("Reference scene")==0);assert(lib.game(1).sub.find("Speed / stability WIP")==0);assert(lib.game(6).sub.find("Research pending")==0);
    };
    int i=find("viewport-testing");test(i);
    // Launch records original system key, no artificial playlist key or accidental favorite.
    lib.launch(1);assert(lib.pendingLaunch()==1&&lib.systemOf(lib.pendingLaunch()).id=="gbc");
    lib.clearLaunch();lib.recordPlay(1,6);assert(lib.gameAt(1).plays==1);
    lib.toggleGameFav(1);lib.arrange();test(find("viewport-testing"));assert(lib.gameAt(1).fav);
    lib.setSearch("Wario");assert(find("search")==0);test(find("viewport-testing"));
    lib.setSearch("");test(find("viewport-testing"));
    auto colors=[&](){int c=find("color-hacks");assert(c>=0);lib.openLibrary(c);assert(lib.shelf(c).colorHacks&&lib.gameCount()==3);
        assert(lib.gameKey(0)=="gb/Metroid II (Color Hack DX).gb");
        assert(lib.gameKey(1)=="gba/Pokemon Emerald (Color Hack Palette).gba");
        assert(lib.gameKey(2)=="gbc/Super Mario Land 2 DX.zip");
        assert(lib.systemOf(1).id=="gba");
        assert(lib.game(0).sub.find("Installed color hack")==0);
        lib.launch(2);assert(lib.pendingLaunch()==2&&lib.systemOf(2).id=="gbc");lib.clearLaunch();
    };
    colors();lib.setSearch("Mario");colors();lib.setSearch("");colors();
    assert(viewportqa::match("gba","Rayman Advance","").group!=viewportqa::Group::None);
    assert(viewportqa::match("gba","Rayman 3","").group!=viewportqa::Group::None);
    assert(viewportqa::match("gba","Mario Kart - Super Circuit","").group!=viewportqa::Group::None);
    assert(colorqa::match("gbc","Wario Land RE v1.2","")!=colorqa::Kind::None);
    assert(viewportqa::collectionCommand(viewportqa::Engine::MichaelBoy,true,"'game.gb'")=="MIKEOS_VIEWPORT_TEST=1 /usr/libexec/banana/run-gameman gambatte 'game.gb'");
    assert(viewportqa::collectionCommand(viewportqa::Engine::MichaelBoyAdvance,true,"'game.gba'")=="MIKEOS_VIEWPORT_TEST=1 /usr/libexec/banana/run-t2mgba 'game.gba'");
    assert(viewportqa::collectionCommand(viewportqa::Engine::MichaelDS,true,"'game.nds'")=="MIKEOS_VIEWPORT_TEST=1 /usr/libexec/banana/run-bananads 'game.nds'");
    assert(viewportqa::collectionCommand(viewportqa::Engine::MichaelBoy,false,"'color.gb'").find("MIKEOS_VIEWPORT_TEST")==std::string::npos);
    fs::remove_all(root);std::cout<<"PASS 8 WIP and 3 color collection entries, sorted QA order, original launcher/key, status labels, favorites, play-count and search remap\n";
}
