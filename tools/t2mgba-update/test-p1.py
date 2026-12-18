from pathlib import Path
import subprocess,sys,tempfile
s=Path(sys.argv[1]).read_text()
impl=s[s.index("static SDL_GameController* mirrors"):s.index("/* Single-pass scanout compositor")]
stub="""
#include <assert.h>
typedef int SDL_JoystickID;
typedef struct {int id,attached;unsigned keys;} SDL_GameController;
static SDL_GameController pads[]={{0,1,1},{1,1,2},{2,1,4}};
static int n=3,refs;
static int SDL_NumJoysticks(void){return n;}
static SDL_GameController* SDL_GameControllerGetJoystick(SDL_GameController*p){return p;}
static int SDL_JoystickInstanceID(SDL_GameController*p){return p->id;}
static int SDL_JoystickGetDeviceInstanceID(int i){return pads[i].id;}
static int SDL_IsGameController(int i){return pads[i].attached;}
static SDL_GameController* SDL_GameControllerOpen(int i){++refs;return &pads[i];}
static void SDL_GameControllerClose(SDL_GameController*p){(void)p;--refs;}
static int SDL_GameControllerGetAttached(SDL_GameController*p){return p->attached;}
static unsigned keys(SDL_GameController*p){return p->keys;}
"""
main="""
int main(void){
 int quit=0;
 mirror_refresh(&pads[0]); assert(refs==2 && mirror_count==2);
 assert(mirror_keys(1,&quit)==7 && !quit);
 pads[1].keys=8; assert(mirror_keys(1,&quit)==13 && !quit);
 pads[2].attached=0; mirror_refresh(&pads[0]); assert(refs==1 && mirror_count==1);
 assert(mirror_keys(1,&quit)==9 && !quit);
 pads[1].keys=12; assert(mirror_keys(1,&quit)==13 && quit);
 mirror_close(); assert(!refs);
}
"""
with tempfile.TemporaryDirectory() as d:
 p=Path(d)/"p1.c";p.write_text(stub+impl+main)
 subprocess.run(["cc","-std=c11","-Wall","-Wextra","-Werror",str(p),"-o",d+"/p1"],check=True)
 subprocess.run([d+"/p1"],check=True)
print("PASS: same Player 1, disconnect, no mixed-controller quit chord, no leaked SDL references")
