#!/usr/bin/env python3
"""Narrow UI overlay for the RG DS menu cleanup and CPAD selector."""
from pathlib import Path
import sys

root = Path(sys.argv[1]) / "ui/src"

def replace(file, old, new):
    path = root / file
    s = path.read_text()
    if s.count(old) != 1:
        raise SystemExit(f"{file}: expected one anchor {old[:85]!r}")
    path.write_text(s.replace(old, new, 1))

replace("library.cpp", "defs.push_back(SystemDef());\n\t\t\t\tcur = &defs.back();\n\t\t\t\tcur->id = cur->folder = lower(ln.substr(1, ln.size() - 2));", '''const auto id = lower(ln.substr(1, ln.size() - 2));
                // Old per-card systems.conf overrides must not restore retired stock shelves.
                if (id == "museum" || id == "azdesktop_firefox" || id == "azdesktop_archive" ||
                    id == "azdesktop_files" || id == "azdesktop_editor" || id == "azdesktop_instagram" ||
                    id == "instagram") { cur = nullptr; continue; }
                defs.push_back(SystemDef());
                cur = &defs.back();
                cur->id = cur->folder = id;''')
replace("settings.cpp", 'const std::string bds = "/data/bananads/bananads.conf";',
'''const std::string bds = "/data/bananads/bananads.conf";
            add(BD, "nds", "CPAD stick", "Stick for enabled CPAD patches in BananaDS. Takes effect on the next launch.",
                bds, "input.cpad_stick", { "Left Stick", "Right Stick" }, { "left", "right" });
            items.back().def = "left";''')

replace("input.h", "#include <functional>", "#include <functional>\n#include <bitset>")
replace("input.h", "void open(const std::string& bottomTouch, int panelW, int panelH);",
        "void open(const std::string& bottomTouch, int panelW, int panelH, bool rightNav = false);")
p = root / "input.h"
s = p.read_text()
start = s.index("\t\t\t// the left stick as a d-pad")
end = s.index("\n\t\t};", start)
p.write_text(s[:start] + '''            // Each physical axis has its own calibrated range and hysteresis.
            struct Axis { int mid = 0, half = 0, dir = 0; };
            Axis sticks[4];
            std::bitset<8> directionButtons;
''' + s[end:])
replace("input.h", "std::vector<Dev> devs;", "std::vector<Dev> devs;\n\t\tint heldDirections[4] = {};")

replace("input.cpp", "void Input::open(const std::string& bottomTouch, int panelW, int panelH)",
        '''static constexpr int stickCodes[] = {ABS_X, ABS_Y, ABS_RX, ABS_RY};
    static int directionButton(int code)
    {
        switch (code) {
        case BTN_DPAD_LEFT: return 0; case BTN_DPAD_RIGHT: return 1;
        case BTN_DPAD_UP: return 2; case BTN_DPAD_DOWN: return 3;
        case KEY_LEFT: return 4; case KEY_RIGHT: return 5;
        case KEY_UP: return 6; case KEY_DOWN: return 7;
        default: return -1;
        }
    }

    void Input::open(const std::string& bottomTouch, int panelW, int panelH, bool rightNav)''')
p = root / "input.cpp"
s = p.read_text()
start = s.index("\t\t\t\t// a pad's left stick")
end = s.index("\t\t\t\tunsigned long types", start)
p.write_text(s[:start] + '''                // Do not interpret trigger axes on devices lacking a full right-stick pair.
                for (int pair = 0; pair < (rightNav ? 2 : 1); ++pair)
                {
                    const int i = pair * 2;
                    if (!testBit(abs, stickCodes[i]) || !testBit(abs, stickCodes[i + 1])) continue;
                    input_absinfo ai[2] = {};
                    if (ioctl(fd, EVIOCGABS(stickCodes[i]), &ai[0]) != 0 ||
                        ioctl(fd, EVIOCGABS(stickCodes[i + 1]), &ai[1]) != 0 ||
                        ai[0].maximum - ai[0].minimum < 16 || ai[1].maximum - ai[1].minimum < 16) continue;
                    for (int a = 0; a < 2; ++a)
                    {
                        dv.sticks[i + a].mid = (ai[a].minimum + ai[a].maximum) / 2;
                        dv.sticks[i + a].half = (ai[a].maximum - ai[a].minimum) / 2;
                    }
                }
''' + s[end:])
replace("input.cpp", "if (dv.stick) { set(ABS_X); set(ABS_Y); }",
        "for (int a = 0; a < 4; ++a) if (dv.sticks[a].half) set(stickCodes[a]);")
replace("input.cpp", "devs.clear();", "devs.clear();\n\t\tfor (int& held : heldDirections) held = 0;")
replace("input.cpp", "for (int i = 0; i < n / (int)sizeof(input_event); i++)",
'''// Emit one press/release per direction across both sticks, hats, and buttons.
            auto direction = [&](Key k, bool down, const input_event& e) {
                auto& count = heldDirections[int(k) - int(Key::LEFT)];
                if (down ? ++count != 1 : --count != 0) return;
                InputEvent o;
                o.type = down ? InputEvent::PRESS : InputEvent::RELEASE;
                o.key = k;
                o.code = e.type == EV_KEY ? e.code : 0;
                sink1(o, e);
            };
            auto axis = [&](int& last, int next, bool y, const input_event& e) {
                if (last == next) return;
                const Key neg = y ? Key::UP : Key::LEFT, pos = y ? Key::DOWN : Key::RIGHT;
                if (last) direction(last < 0 ? neg : pos, false, e);
                if (next) direction(next < 0 ? neg : pos, true, e);
                last = next;
            };
            for (int i = 0; i < n / (int)sizeof(input_event); i++)''')
replace("input.cpp", "if (k == Key::NONE) continue;\n\t\t\t\t\tInputEvent o;",
'''if (k == Key::NONE) continue;
                    const int db = directionButton(e.code);
                    if (db >= 0)
                    {
                        const bool down = e.value != 0;
                        if (dv->directionButtons[db] != down)
                        {
                            dv->directionButtons[db] = down;
                            direction(k, down, e);
                        }
                        continue;
                    }
                    InputEvent o;''')
p = root / "input.cpp"
s = p.read_text()
start = s.index("\t\t\t\telse if (e.type == EV_ABS && dv->stick")
end = s.index("\n\t\t\t}\n", start)
p.write_text(s[:start] + '''                else if (e.type == EV_ABS)
                {
                    if (e.code == ABS_HAT0X || e.code == ABS_HAT0Y)
                        axis(e.code == ABS_HAT0Y ? dv->hatY : dv->hatX,
                             (e.value > 0) - (e.value < 0), e.code == ABS_HAT0Y, e);
                    else for (int a = 0; a < 4; ++a)
                    {
                        auto& st = dv->sticks[a];
                        if (e.code == stickCodes[a] && st.half)
                            axis(st.dir, stickStep(st.dir, e.value - st.mid, st.half), (a & 1) != 0, e);
                    }
                }''' + s[end:])

p = root / "main.cpp"
s = p.read_text()
a = "\tinput.open(o.touch, disp.width(), disp.height());"
assert s.count(a) == 2
b = "\t\tdrawn = false;\t// the menu is drawn afresh when the panels come back"
assert s.count(b) == 1
s = s.replace(b, "\t\tif (panel) input.open(o.touch, disp.width(), disp.height()); // game companion: no right-stick navigation\n" + b)
p.write_text(s.replace(a, "\tinput.open(o.touch, disp.width(), disp.height(), true);")
             .replace("if (input.rescanDue()) input.open(o.touch, disp.width(), disp.height());",
                      "if (input.rescanDue()) { input.open(o.touch, disp.width(), disp.height(), true); rep.key = Key::NONE; }"))

# Use the same groups as Game sort → Region.
regions = [("usa", "USA / North America"), ("europe", "Europe"), ("japan", "Japan"),
           ("world", "World"), ("multi", "Multi-region"), ("korea", "Korea"),
           ("china", "China"), ("taiwan", "Taiwan"), ("asia", "Asia"),
           ("australia", "Australia / NZ"), ("latam", "Latin America"),
           ("other", "Other"), ("unknown", "Unknown")]
keys = ", ".join(f'"hide_region.{k}"' for k, _ in regions)
rows = "\n".join(f'''        add("Hidden regions", "picture", "{label}",
            "Show or hide this region group across all systems. Games and saves stay on storage.",
            menu, "hide_region.{key}", {{ "Show", "Hide" }}, {{ "show", "hide" }});
        items.back().def = "show";''' for key, label in regions)
replace("settings.cpp", 'add(D, "picture", "Menu look",',
        '''add(D, "picture", "Hidden regions", "Choose which regional game groups to hide across the library.", "", "hidden_regions", {}, {}, Item::PAGE);
''' + rows + '\n        add(D, "picture", "Menu look",')
replace("settings.cpp", '{ "shelves", "Shown systems" },',
        '{ "shelves", "Shown systems" },\n                { "hidden_regions", "Hidden regions" },')
replace("settings.cpp", 'if (it.key.compare(0, 6, "shelf.") == 0) return SHELVES;',
        'if (it.key.compare(0, 6, "shelf.") == 0 || it.key.compare(0, 12, "hide_region.") == 0) return SHELVES;')
replace("settings.cpp", '"Shown systems", "Menu sounds"', '"Shown systems", "Hidden regions", "Menu sounds"')
replace("settings.cpp", '"BananaDS", { "Shader", "3D resolution",',
        '"BananaDS", { "CPAD stick", "Shader", "3D resolution",')
defs = "\n".join(f'            {{ "hide_region.{k}", "show", ENUM, SHOW_HIDE, 0, 0 }},' for k, _ in regions)
replace("settings_defaults.cpp", 'const KeyDef KEYS[] = {',
        '''const char* const SHOW_HIDE[] = { "show", "hide", nullptr };
        const KeyDef KEYS[] = {
''' + defs)
replace("library.cpp", 'std::map<std::string, std::string> modes = shelfModes();',
        '''std::map<std::string, std::string> modes = shelfModes();
        static const char* const regionKeys[] = { ''' + keys + ''' };
        unsigned hideRegions = 0;
        for (unsigned i = 0; i < sizeof regionKeys / sizeof *regionKeys; ++i)
        {
            auto it = modes.find(regionKeys[i]);
            if (it != modes.end() && it->second == "hide") hideRegions |= 1u << i;
        }''')
replace("library.cpp", 'if (k.compare(0, 6, "shelf.") == 0) m[k.substr(6)] = v;',
        '''if (k.compare(0, 6, "shelf.") == 0) m[k.substr(6)] = v;
            else if (k.compare(0, 12, "hide_region.") == 0) m[k] = v;''')
anchor = 'g.region = regionGroup(it == gl.end() ? "" : it->second.region, stem);'
replace("library.cpp", anchor, anchor + '''
                    if ((hideRegions & (1u << g.region)) &&
                        std::any_of(def.exts.begin(), def.exts.end(), [](const std::string& ext) { return ext != "app"; }))
                        continue;''')
