#pragma once
#include "viewport-test-playlist.h"
namespace colorqa {
enum class Kind { None, Installed, Named };
inline bool word(const std::string& s,const std::string& key) {
    auto p=(" "+s+" ").find(" "+key+" ");
    return p!=std::string::npos;
}
inline Kind match(std::string_view system,std::string_view title,std::string_view filename) {
    if(system!="gb"&&system!="gbc"&&system!="gba") return Kind::None;
    // A managed patch copy has its own unique suffix. No bare original or
    // official Game Boy Color re-release is called a hack just because it is DX.
    auto f=viewportqa::normalize(filename),t=viewportqa::normalize(title);
    if(word(f,"color hack")||word(f,"colour hack")) return Kind::Installed;
    for(const auto& s:{f,t}) {
        for(const char* term:{"color restoration","colour restoration","palette restoration","colorized","colourized","colorization","colourization","full color hack","new colors mode","color correction","colour correction","color enhancement","colour enhancement"}) {
            if(word(s,term)) return Kind::Named;
        }
        if(system!="gba"&&(word(s,"dx")||word(s,"deluxe color"))) {
            for(const char* name:{"super mario land","super mario land 1","super mario land 2","wario land","donkey kong land","donkey kong","mole mania","ninja gaiden shadow","kirbys dream land","metroid 2","metroid ii","mega man world","mega man","rockman world","final fantasy adventure","kid dracula","gargoyles quest","tetris attack","solar striker","nemesis","gradius","teenage mutant ninja turtles","battletoads","burger time deluxe","bionic commando","bubble bobble","adventures of lolo","quarth","puzzle bobble","batman","duck tales","ducktales","trip world","dr mario","spankys quest","faceball 2000","picross 2","marios picross","kid icarus","balloon kid","final fantasy legend","game boy gallery","castlevania the adventure","castlevania ii belmonts revenge"}) {
                if(viewportqa::prefix(s,name)) return Kind::Named;
            }
        }
    }
    return Kind::None;
}
inline const char* label(Kind kind) {
    return kind==Kind::Installed?"Installed color hack":"Color hack";
}
}
