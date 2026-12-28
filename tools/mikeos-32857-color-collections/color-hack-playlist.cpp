#include "color-hack-playlist.h"
#include <cassert>
#include <iostream>
int main() {
    using namespace colorqa;
    assert(match("gbc","Super Mario Land 2 DX","")==Kind::Named);
    assert(match("gb","renamed","Super Mario Land DX (World)")==Kind::Named);
    assert(match("gba","Wario Land 4","Wario Land 4 (Color Hack SNES Colors)")==Kind::Installed);
    assert(match("gba","Yoshi's Island (Palette Restoration)","")==Kind::Named);
    assert(match("gbc","Link's Awakening DX","")==Kind::None);
    assert(match("gbc","Super Mario Bros Deluxe","")==Kind::None);
    assert(match("gbc","Wario Land II","")==Kind::None);
    assert(match("gba","Pokemon Emerald","")==Kind::None);
    assert(match("nds","Mario (Color Hack Patch)","")==Kind::None);
    assert(viewportqa::match("nds","Yoshi's Island DS (USA)","").order==500);
    assert(viewportqa::match("nds","Wario - Master of Disguise","").order==510);
    assert(viewportqa::engine("nds",true,"gpsp")==viewportqa::Engine::MichaelDS);
    assert(viewportqa::priority(viewportqa::match("gbc","Super Mario Bros Deluxe",""))<viewportqa::priority(viewportqa::match("gbc","Super Mario Land 2 DX","")));
    std::cout<<"PASS color aliases, managed variants, official DX excluded, GB/GBC/GBA routes, DS WIP and reference priority\n";
}
