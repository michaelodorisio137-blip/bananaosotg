"""Apply after the existing T2mGBA frontend overlays."""
from pathlib import Path
import sys
p=Path(sys.argv[1])
s=p.read_text()
def edit(a,b):
    global s
    assert s.count(a)==1,(a,s.count(a))
    s=s.replace(a,b)
before="/* Single-pass scanout compositor"
i=s.index(before)
s=s[:i]+"""/* Keep the primary's menu and rumble behavior. Secondary pads feed the same
 * GBA keypad via the existing preset path, and have no persisted bindings. */
static SDL_GameController* mirrors[16];
static unsigned mirror_count;
static void mirror_close(void){
    while(mirror_count)SDL_GameControllerClose(mirrors[--mirror_count]);
}
static void mirror_refresh(SDL_GameController* primary){
    mirror_close();
    SDL_JoystickID id=primary?SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(primary)):-1;
    for(int i=0;i<SDL_NumJoysticks()&&mirror_count<16;i++)
        if(SDL_IsGameController(i)&&SDL_JoystickGetDeviceInstanceID(i)!=id){
            SDL_GameController* p=SDL_GameControllerOpen(i);
            if(p)mirrors[mirror_count++]=p;
        }
}
static unsigned mirror_keys(unsigned primary,int* quit){
    unsigned merged=primary;
    for(unsigned i=0;i<mirror_count;i++)if(SDL_GameControllerGetAttached(mirrors[i])){
        unsigned current=keys(mirrors[i]);
        if((current&12)==12)*quit=1;
        merged|=current;
    }
    return merged;
}

"""+s[i:]
edit("    pad=pad_open();","    pad=pad_open();mirror_refresh(pad);")
anchor="            if(e.type==SDL_CONTROLLERDEVICEREMOVED&&pad&&!SDL_GameControllerGetAttached(pad)){gba_rumble(&rumble,0);rumble_pad=NULL;SDL_GameControllerClose(pad);pad=pad_open();guide_pressed=0;}"
edit(anchor,anchor+"\n            if(e.type==SDL_CONTROLLERDEVICEADDED||e.type==SDL_CONTROLLERDEVICEREMOVED)mirror_refresh(pad);")
edit("        unsigned k=keys(pad);if(quit||(k&12)==12)break;c->setKeys(c,k);","        unsigned primary_keys=keys(pad);int pad_quit=(primary_keys&12)==12;\n        unsigned k=mirror_keys(primary_keys,&pad_quit);if(quit||pad_quit)break;c->setKeys(c,k);")
edit("    gba_rumble(&rumble,0);rumble_pad=NULL;motion_close();","    mirror_close();gba_rumble(&rumble,0);rumble_pad=NULL;motion_close();")
p.write_text(s)
