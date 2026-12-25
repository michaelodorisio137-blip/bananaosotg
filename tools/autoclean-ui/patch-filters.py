#!/usr/bin/env python3
from pathlib import Path
import sys
r=Path(sys.argv[1])/'src'
def rep(p,a,b):
 s=p.read_text()
 assert s.count(a)==1, (p.name,a,s.count(a))
 p.write_text(s.replace(a,b,1))
d=r/'settings_defaults.cpp'
rep(d,'const char* const N64_TEXTURE_FILTER[] = { "3point", "standard", "nearest", nullptr };','''const char* const N64_TEXTURE_FILTER[] = { "3point", "standard", "nearest", nullptr };
        const char* const PSX_TEXTURE_FILTER[] = { "nearest", "bilinear", nullptr };
        const char* const SATURN_TEXTURE_FILTER[] = { "point", "bilinear", nullptr };''')
rep(d,'{ "rgds_n64_texfilter", "3point", ENUM, N64_TEXTURE_FILTER, 0, 0, true },','''{ "rgds_n64_texfilter", "3point", ENUM, N64_TEXTURE_FILTER, 0, 0, true },
            { "rgds_psx_texfilter", "nearest", ENUM, PSX_TEXTURE_FILTER, 0, 0, true },
            { "rgds_saturn_texfilter", "point", ENUM, SATURN_TEXTURE_FILTER, 0, 0, true },''')
p=r/'settings.cpp'
# Only user-facing labels; emulator IDs, save keys and route choices unchanged.
for a,b in [
 ('{ "fceumm", "FCEUmm" }','{ "fceumm", "OriginalMichael" }'),
 ('{ "banananes", "OriginalMichael" }','{ "banananes", "BananaNES (legacy)" }'),
 ('{ "genesis_plus_gx_wide", "Genesis Plus GX Wide" }','{ "genesis_plus_gx_wide", "MichaelDrive" }'),
 ('{ "pcsx_rearmed", "PCSX ReARMed" }','{ "pcsx_rearmed", "MichaelStation" }'),
 ('{ "mupen64plus_next", "Mupen64Plus-Next" }','{ "mupen64plus_next", "Michael64" }'),
 ('{ "yabasanshiro", "YabaSanshiro" }','{ "yabasanshiro", "SegaMichael" }')
]:rep(p,a,b)
rep(p,'GLideN64\'s own 3D texture filtering, not a screen shader.','GLideN64\'s own 3D texture filtering, not a screen shader. L3 cycles it during play.')
rep(p,'''            // RG DS: independent per-system GPU screen filter, never a texture override.''','''            add(PS, "picture", "PlayStation textures",
                "MichaelStation polygon texture sampling, not a screen shader. L3 toggles it during play.",
                menu, "rgds_psx_texfilter", { "Nearest", "Bilinear" }, { "nearest", "bilinear" });
            items.back().def = "nearest";
            items.back().hints = { "Original point sampling; fastest.", "Blend neighboring polygon texture samples." };
            add(PS, "picture", "Saturn textures",
                "SegaMichael VDP2 background texture sampling, not a screen shader. L3 toggles it during play.",
                menu, "rgds_saturn_texfilter", { "Point", "Bilinear" }, { "point", "bilinear" });
            items.back().def = "point";
            items.back().hints = { "Original point sampling; fastest.", "Filter VDP2 backgrounds; VDP1 sprites and polygons remain native." };
            // RG DS: independent per-system GPU screen filter, never a texture override.''')
rep(p,'{ "Picture & sound", { "Shader", "Screen border", "VSync", "Audio latency", "Integer scaling" } }','{ "Picture & sound", { "Shader", "Nintendo 64 textures", "PlayStation textures", "Saturn textures", "Screen border", "VSync", "Audio latency", "Integer scaling" } }')
rep(p,'3D texture sampling (experimental)", "Gengis polygon texture sampling; native 2D is untouched. Filtered modes may be slower.', '3D texture sampling", "Gengis polygon texture sampling; native 2D is untouched. L3 cycles during play. Filtered modes may be slower.')
rep(p,'{ "MichaelDS", { "CPAD stick", "3D resolution", "CPU clock"', '{ "MichaelDS", { "CPAD stick", "3D resolution", "3D texture sampling", "CPU clock"')
# Expose the reserved hotkey in existing button settings rather than falsely showing it as unused.
rep(p,'''const std::string h = help + (std::string(b) == "R3" ? " (The RG DS Plus has no R3.)" : "");
				add(section, icon, b, h.c_str(), file, kind == Item::INFO ? "hk" : key.c_str(), names, values, kind);''','''std::string h = help + (std::string(b) == "R3" ? " (The RG DS Plus has no R3.)" : "");
                std::string label=b;
                if(std::string(b)=="L3"&&prefix=="nds_btn_") {
                    label="L3 / F+L3";
                    h="MichaelDS: L3 cycles 3D texture filtering. The selected mapping is available with F+L3; other DS cores retain their mapping.";
                }
                if(std::string(b)=="L3"&&prefix=="ra_btn_"&&(suffix==".n64"||suffix==".psx"||suffix==".saturn")) {
                    h+=" On the modified MikeOS core, L3 also cycles its texture filtering.";
                }
				add(section, icon, label.c_str(), h.c_str(), file, kind == Item::INFO ? "hk" : key.c_str(), names, values, kind);''')
m=r/'main.cpp'
rep(m,'else if (op == "plazaphonetest" && getenv("MIKEOS_PHONE_ENTRY_TEST"))','''else if (op == "textureoptiontest" && getenv("MIKEOS_TEXTURE_UI_TEST"))
        {
            settings.openSection("Picture & sound");
            settings.press(Key::DOWN); settings.press(Key::DOWN);
            settings.press(Key::RIGHT);
            if(getConfValue(o.data + "/settings.conf", "rgds_psx_texfilter", "nearest") != "bilinear") return 51;
            settings.press(Key::DOWN); settings.press(Key::RIGHT);
            if(getConfValue(o.data + "/settings.conf", "rgds_saturn_texfilter", "point") != "bilinear") return 52;
            settings.press(Key::LEFT);
            if(getConfValue(o.data + "/settings.conf", "rgds_saturn_texfilter", "bilinear") != "point") return 53;
            settings.press(Key::UP); settings.press(Key::LEFT);
            if(getConfValue(o.data + "/settings.conf", "rgds_psx_texfilter", "bilinear") != "nearest") return 54;
            logf("PASS PS1 and Saturn texture settings use real menu input and persist both modes");
        }
        else if (op == "plazaphonetest" && getenv("MIKEOS_PHONE_ENTRY_TEST"))''')
