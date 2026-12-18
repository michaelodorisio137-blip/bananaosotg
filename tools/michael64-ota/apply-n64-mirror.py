#!/usr/bin/env python3
from pathlib import Path
import sys
folder = Path(sys.argv[1]) / "src"
plugin = folder / "plugin.c"
s = plugin.read_text()
for a, b in [
    ("static int romopen = 0;", '#include "rgds-p1-mirror.inc"\n\nstatic int romopen = 0;'),
    ("    PluginStartupPump();", "    mirror_init();\n    PluginStartupPump();"),
    ("    /* quit the joystick subsystem if necessary */", "    mirror_quit();\n\n    /* quit the joystick subsystem if necessary */"),
    ("    load_configuration(0);",
     """    load_configuration(0);
    /* The built-in manual mapping belongs to that pad, not SDL index 0. */
    m64p_handle rgds_p1;
    if (mirror_enabled && controller[0].device == 0 &&
        ConfigOpenSection("Input-SDL-Control1", &rgds_p1) == M64ERR_SUCCESS &&
        ConfigGetParamInt(rgds_p1, "mode") == 0) {
        const char *bound = ConfigGetParamString(rgds_p1, "name");
        if (bound && strcasecmp(bound, "retrogame_joypad") == 0) {
            for (int j = 0, n = SDL_NumJoysticks(); j < n; ++j) {
                const char *name = SDL_JoystickNameForIndex(j);
                if (name && strcasecmp(name, "retrogame_joypad") == 0) {
                    controller[0].device = j;
                    break;
                }
            }
        }
    }"""),
    ("    *Keys = controller[Control].buttons;", "    *Keys = controller[Control].buttons;\n    if (Control == 0) mirror_get(Keys);"),
]:
    assert s.count(a) == 1, a
    s = s.replace(a,b)
(folder / "rgds-p1-mirror.inc").write_bytes(Path(__file__).with_name("rgds-p1-mirror.inc").read_bytes())
plugin.write_text(s)

