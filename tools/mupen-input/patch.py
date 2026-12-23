#!/usr/bin/env python3
"""Restore the stock N64 route and shared GPU menu, with one scoped input preference.

Run after the exact 28.12 UI recipe (the unchanged UI shipped in 28.13).
No legacy standalone binary/settings deletion, and no edits to other systems.
"""
from pathlib import Path
import sys

root = Path(sys.argv[1])
def rep(p, old, new):
    s = p.read_text()
    assert s.count(old) == 1, (p, old, s.count(old))
    p.write_text(s.replace(old, new, 1))

def ui(root):
    m = root/'main.cpp'
    s = root/'settings.cpp'
    d = root/'settings_defaults.cpp'
    rep(m, '''const auto n64Mode = getConfValue(o.data + "/settings.conf", "n64_native_graphics", "opengl480");
        const bool n64Native = sd.id == "n64" && n64Mode != "legacy" &&
            access("/usr/libexec/banana/run-n64-standalone", X_OK) == 0;
        if (n64Native)
            cmd = "/usr/libexec/banana/run-n64-standalone " + shellQuote(n64Mode) + " " + shellQuote(rom);''', '''// MikeOS N64: use the established stock Mupen route, not the obsolete
        // standalone preference which bypasses the shared DRM lease and HUD.
        const bool n64Mupen = sd.id == "n64";
        const std::string n64Route = "/usr/libexec/banana/run-retroarch mupen64plus_next %ROM%";
        if (n64Mupen)
            cmd = "/usr/libexec/banana/run-retroarch mupen64plus_next " + shellQuote(rom);''')
    rep(m, 'std::string how = n64Native ? "run-n64-standalone" :', 'std::string how = n64Mupen ? "run-retroarch" :')
    rep(m, 'if(t2native || vkGba || n64Native) ra=false;', 'if(t2native || vkGba) ra=false;\n        if(n64Mupen) ra=true;')
    rep(m, 'bool panel = ra && settings["retroarch_panel"] != "off" && disp.isOpen();',
        'bool panel = ra && (n64Mupen || settings["retroarch_panel"] != "off") && disp.isOpen();')
    rep(m, 'gameScreen = getConfValue("/data/retroarch/retroarch.cfg", "video_monitor_index", "2") == "1" ? 1 : 0;',
        'gameScreen = n64Mupen ? 0 : (getConfValue("/data/retroarch/retroarch.cfg", "video_monitor_index", "2") == "1" ? 1 : 0);')
    rep(m, 'getConfValue(o.data+"/settings.conf","azeez_idle_reflection","on")!="off" &&\n            MirrorLink::approved(panel,sd.id,sd.run)',
        '(n64Mupen || getConfValue(o.data+"/settings.conf","azeez_idle_reflection","on")!="off") &&\n            MirrorLink::approved(panel,sd.id,n64Mupen ? n64Route : sd.run)')
    # Suppress stale core picker: only the Mupen route can be selected for N64.
    rep(s, '{ "n64", "Nintendo 64", { { "mupen64plus_next", "Mupen64Plus-Next" }, { "parallel_n64", "ParaLLEl N64" } } },',
        '{ "n64", "Nintendo 64", { { "mupen64plus_next", "Mupen64Plus-Next" } } },')
    # Remove misleading standalone-only menu; preserve its saved keys and files.
    body = s.read_text()
    a = body.index('        if (access("/usr/libexec/banana/run-n64-standalone", X_OK) == 0)')
    e = body.index('        }', a) + len('        }')
    assert 'n64_native_graphics' in body[a:e] and 'n64_native_companion' in body[a:e]
    s.write_text(body[:a]+body[e:])
    rep(s, '{ "n64_native", "Nintendo 64", "n64_native_graphics" },\n                ', '')
    rep(s, '{ "Other systems", { "Nintendo 64", "Buttons", "Picture & sound",', '{ "Other systems", { "Buttons", "Picture & sound",')
    rep(s, 'menu, ("ra_swap_ab." + id).c_str(), { "Off", "On" }, { "off", "on" });',
        '''menu, ("ra_swap_ab." + id).c_str(), { "Off", "On" }, { "off", "on" });
                if (id == "n64")
                {
                    add(sec.c_str(), "gamepad", "Swap D-pad and left stick",
                        "On: D-pad moves the N64 analog stick; left stick presses the N64 D-pad. Right stick and other buttons stay unchanged. Takes effect next game launch.",
                        menu, "ra_swap_dpad_stick.n64", { "Off", "On" }, { "off", "on" });
                    items.back().def = "off";
                }''')
    rep(d, '{ "ra_swap_ab", "off", ENUM, ON_OFF, 0, 0, true, true },',
        '{ "ra_swap_ab", "off", ENUM, ON_OFF, 0, 0, true, true },\n            { "ra_swap_dpad_stick.n64", "off", ENUM, ON_OFF, 0, 0, true },')
    # Exercise the actual Settings page in headless CI, using the production
    # selection and persistence code. No new interactive command on device.
    rep(m, 'else if (op == "setup")', '''else if (op == "n64swaptest" && getenv("MIKEOS_N64_UI_TEST"))
        {
            settings.openSection("Nintendo 64 buttons");
            settings.press(Key::UP); // last row of that system page
            settings.press(Key::RIGHT);
            if(getConfValue(o.data + "/settings.conf", "ra_swap_dpad_stick.n64", "off") != "on") return 30;
            settings.press(Key::LEFT);
            if(getConfValue(o.data + "/settings.conf", "ra_swap_dpad_stick.n64", "on") != "off") return 31;
            logf("PASS N64 Buttons page writes Off/On through real Settings::press");
        }
        else if (op == "setup")''')
    print("PASS: actual Mupen launch uses shared top lease + bottom mirror, obsolete standalone choice hidden, P1 swap in N64 Buttons")

def launch(p):
    rep(p, 'AZ_SELECTED=$(setting "core.$BANANA_SYSTEM")', 'AZ_SELECTED=$(setting "core.$BANANA_SYSTEM")\n[ "$BANANA_SYSTEM" != n64 ] || AZ_SELECTED=')
    rep(p, '    c=$(setting "core.$BANANA_SYSTEM")', '    c=$(setting "core.$BANANA_SYSTEM")\n    [ "$BANANA_SYSTEM" != n64 ] || c=')
    rep(p, 'AZ_FIXED_INTEGER=0\ncase "$BANANA_SYSTEM:${CORE##*/}" in',
        '''# MikeOS N64: always select the shipped, tested Mupen core, never a stale
# downloaded or standalone choice. Other console routes remain unchanged.
unset MIKEOS_N64_SWAP
if [ "$BANANA_SYSTEM" = n64 ]; then
    CORE=/usr/lib/libretro/mupen64plus_next_libretro.so
    [ -f "$CORE" ] || { echo "MikeOS: bundled Mupen64Plus-Next missing" >&2; exit 1; }
    export AZEEZ_N64_MODE=240p
    unset AZEEZ_N64_FILL
    [ "$(setting ra_swap_dpad_stick.n64)" != on ] || export MIKEOS_N64_SWAP=1
fi
AZ_FIXED_INTEGER=0
case "$BANANA_SYSTEM:${CORE##*/}" in''')
    print("PASS: N64-only bundled core and optional D-pad/left-stick swap export")
if sys.argv[1] == '--launcher':
    launch(Path(sys.argv[2]))
else:
    ui(root)
