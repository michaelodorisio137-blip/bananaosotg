"""Integrate the standalone N64 launcher with the released RG DS UI."""
from pathlib import Path
import sys
root = Path(sys.argv[1]) / 'ui/src'

def replace(file, old, new):
    p = root / file
    text = p.read_text()
    if text.count(old) != 1:
        raise SystemExit(f'{file}: expected one {old!r}')
    p.write_text(text.replace(old, new, 1))

replace('settings.cpp', 'const char* O = "Other systems";', '''const char* O = "Other systems";
        if (access("/usr/libexec/banana/run-n64-standalone", X_OK) == 0)
        {
            add(O, "gamepad", "Nintendo 64", "Graphics and resolution for standalone N64 games.", "", "n64_native", {}, {}, Item::PAGE);
            add("Nintendo 64", "gamepad", "Graphics mode", "Takes effect next launch. Vulkan uses experimental direct output; OpenGL ES is the default.", menu, "n64_native_graphics",
                { "OpenGL ES 480p", "OpenGL ES 240p (2x)", "Vulkan 240p (2x)", "Vulkan 480p", "Previous emulator" }, { "opengl480", "opengl240", "vulkan240", "vulkan480", "legacy" });
            items.back().def = "opengl480";
            add("Nintendo 64", "gamepad", "Bottom-screen settings card", "OpenGL only. Shows current graphics settings; use this menu to change them before launch.", menu, "n64_native_companion", { "Off", "On" }, { "off", "on" });
            items.back().def = "off";
            add("Nintendo 64", "gamepad", "Quit game", "Hold F and press START to return to the library.", "", "n64_native_quit", { "F + START" }, { "" }, Item::INFO);
        }''')
replace('settings.cpp', '{ "ra_picture", "Picture & sound" },', '{ "n64_native", "Nintendo 64", "n64_native_graphics" },\n                { "ra_picture", "Picture & sound" },')
replace('settings.cpp', '{ "Other systems", { "Buttons", "Picture & sound",', '{ "Other systems", { "Nintendo 64", "Buttons", "Picture & sound",')
replace('settings_defaults.cpp', 'const char* const ON_OFF[]', '''const char* const N64_NATIVE_GRAPHICS[] = { "opengl480", "opengl240", "vulkan240", "vulkan480", "legacy", nullptr };
        const char* const ON_OFF[]''')
replace('settings_defaults.cpp', '{ "core.gba",', '''{ "n64_native_graphics", "opengl480", ENUM, N64_NATIVE_GRAPHICS, 0, 0 },
            { "n64_native_companion", "off", ENUM, ON_OFF, 0, 0 },
            { "core.gba",''')
replace('main.cpp', 'const double letGo = nowMs();', '''const auto n64Mode = getConfValue(o.data + "/settings.conf", "n64_native_graphics", "opengl480");
        const bool n64Native = sd.id == "n64" && n64Mode != "legacy" &&
            access("/usr/libexec/banana/run-n64-standalone", X_OK) == 0;
        if (n64Native)
            cmd = "/usr/libexec/banana/run-n64-standalone " + shellQuote(n64Mode) + " " + shellQuote(rom);
        const double letGo = nowMs();''')
replace('main.cpp', 'std::string how = vkGba ? "run-mgba-vulkan" :', 'std::string how = n64Native ? "run-n64-standalone" : vkGba ? "run-mgba-vulkan" :')
replace('main.cpp', 'if(t2native || vkGba) ra=false;', 'if(t2native || vkGba || n64Native) ra=false;')
