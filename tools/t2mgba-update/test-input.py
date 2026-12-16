#!/usr/bin/env python3
"""Exercise the production preset function and SDL input wrapper with synthetic gamepads."""
from pathlib import Path
import os
import subprocess
import sys
import tempfile

source = Path(sys.argv[1]).read_text()
code = source[source.index("static unsigned pad_keys("):source.index("/* Single-pass scanout compositor")]
mock = '#include <assert.h>\n#include <string.h>\ntypedef unsigned char Uint8;\ntypedef struct {const char* name; int buttons[32],axes[32];} SDL_GameController;\nenum { SDL_SCANCODE_X,SDL_SCANCODE_Z,SDL_SCANCODE_BACKSPACE,SDL_SCANCODE_RETURN,\n       SDL_SCANCODE_RIGHT,SDL_SCANCODE_LEFT,SDL_SCANCODE_UP,SDL_SCANCODE_DOWN,\n       SDL_SCANCODE_S,SDL_SCANCODE_A };\nenum { SDL_CONTROLLER_BUTTON_A,SDL_CONTROLLER_BUTTON_B,SDL_CONTROLLER_BUTTON_X,\n       SDL_CONTROLLER_BUTTON_Y,SDL_CONTROLLER_BUTTON_LEFTSHOULDER,SDL_CONTROLLER_BUTTON_RIGHTSHOULDER,\n       SDL_CONTROLLER_BUTTON_BACK,SDL_CONTROLLER_BUTTON_START,SDL_CONTROLLER_BUTTON_DPAD_RIGHT,\n       SDL_CONTROLLER_BUTTON_DPAD_LEFT,SDL_CONTROLLER_BUTTON_DPAD_UP,SDL_CONTROLLER_BUTTON_DPAD_DOWN };\nenum { SDL_CONTROLLER_AXIS_TRIGGERLEFT,SDL_CONTROLLER_AXIS_TRIGGERRIGHT,SDL_CONTROLLER_AXIS_LEFTX,\n       SDL_CONTROLLER_AXIS_LEFTY,SDL_CONTROLLER_AXIS_RIGHTX,SDL_CONTROLLER_AXIS_RIGHTY };\nstatic int control_preset;\nstatic Uint8 k[32];\nstatic const Uint8* SDL_GetKeyboardState(void* unused){(void)unused;return k;}\nstatic int SDL_GameControllerGetButton(SDL_GameController* p,int b){return p->buttons[b];}\nstatic int SDL_GameControllerGetAxis(SDL_GameController* p,int a){return p->axes[a];}\nstatic SDL_GameController* SDL_GameControllerGetJoystick(SDL_GameController* p){return p;}\nstatic const char* SDL_JoystickName(SDL_GameController* p){return p->name;}\n'
body = 'int main(void){\n SDL_GameController dev={.name="retrogame_joypad"};\n dev.buttons[SDL_CONTROLLER_BUTTON_X]=1;\n assert(keys(&dev)==256);\n control_preset=1;\n assert(keys(&dev)==512);\n dev.buttons[SDL_CONTROLLER_BUTTON_X]=0;\n dev.buttons[SDL_CONTROLLER_BUTTON_Y]=1;\n assert(keys(&dev)==2);\n dev.name="external";\n assert(keys(&dev)==512);\n control_preset=0;\n assert(keys(&dev)==256);\n dev.buttons[SDL_CONTROLLER_BUTTON_Y]=0;\n dev.axes[SDL_CONTROLLER_AXIS_TRIGGERLEFT]=32767;\n assert(keys(&dev)==512);\n assert(pad_keys(0,1,1,0,0,0,0,0,0,0,0,0,0)==3);\n assert(pad_keys(0,0,0,1,0,0,0,0,0,0,0,0,0)==512);\n assert(pad_keys(0,0,0,0,1,0,0,0,0,0,0,0,0)==256);\n assert(pad_keys(1,0,0,1,0,0,0,0,0,0,0,0,0)==2);\n assert(pad_keys(1,0,1,0,0,0,0,0,0,0,0,0,0)==1);\n assert(pad_keys(1,0,0,0,1,0,0,0,0,0,0,0,0)==512);\n assert(pad_keys(1,1,0,0,0,0,0,0,0,0,0,0,0)==256);\n assert(pad_keys(2,0,0,0,0,0,0,0,0,0,0,-25000,-25000)==(512|64));\n assert(pad_keys(2,0,0,0,0,0,0,0,0,0,0,25000,25000)==(256|128));\n assert(pad_keys(1,0,0,0,0,0,0,0,0,-25000,-25000,0,0)==(32|64));\n assert(pad_keys(0,0,0,0,0,0,0,1,1,0,0,0,0)==768);\n assert(pad_keys(0,0,0,0,0,1,1,0,0,0,0,0,0)==768);\n assert(!pad_keys(0,0,0,0,0,0,0,0,0,1,-1,15999,-15999));\n}\n'
with tempfile.TemporaryDirectory() as tmp:
    c = Path(tmp) / "test.c"
    exe = Path(tmp) / "test"
    c.write_text(mock + code + body)
    subprocess.run([os.environ.get("CC", "cc"), "-std=c11", "-Wall", "-Wextra", "-Werror", str(c), "-o", str(exe)], check=True)
    subprocess.run([str(exe)], check=True)
print("PASS: all three presets, digital directions, trigger shoulders, and RG DS/external face button routing")
