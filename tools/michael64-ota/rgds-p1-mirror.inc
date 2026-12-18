/* RG DS optional additive Player 1 controller. Does not touch Mupen configs. */
#include <stdint.h>
#include <strings.h>

static SDL_GameController *mirror_pad;
static Uint32 mirror_next_scan;
static int mirror_enabled;

static void mirror_init(void)
{
    const char *e = getenv("AZEEZ_N64_EXTERNAL_P1");
    if (e && strcmp(e,"1")==0 && SDL_InitSubSystem(SDL_INIT_GAMECONTROLLER)==0)
        mirror_enabled=1;
}

static void mirror_close(void)
{
    if (mirror_pad) SDL_GameControllerClose(mirror_pad);
    mirror_pad=NULL;
}

static void mirror_quit(void)
{
    mirror_close();
    if (mirror_enabled) SDL_QuitSubSystem(SDL_INIT_GAMECONTROLLER);
    mirror_enabled=0;
    mirror_next_scan=0;
}

static int mirror_axis(int raw)
{
    const int dead=4096;
    int mag=abs(raw);
    if (mag<=dead)return 0;
    int value=(mag-dead)*80/(32768-dead);
    return raw<0 ? -value : value;
}

static int mirror_reserved(SDL_JoystickID id)
{
    for (int port=0;port<4;++port) {
        SDL_Joystick *joy=controller[port].joystick;
        if (joy && SDL_JoystickInstanceID(joy)==id)return 1;
    }
    return 0;
}

static void mirror_get(BUTTONS *keys)
{
    if (!mirror_enabled)return;
    if (mirror_pad && !SDL_GameControllerGetAttached(mirror_pad)) {
        mirror_close();
        mirror_next_scan=SDL_GetTicks();
    }
    if (!mirror_pad) {
        Uint32 now=SDL_GetTicks();
        if (mirror_next_scan && (Sint32)(now-mirror_next_scan)<0)return;
        mirror_next_scan=now+1000;
        for(int i=0,n=SDL_NumJoysticks(); i<n; ++i){
            const char *name=SDL_JoystickNameForIndex(i);
            if (!name || !strcasecmp(name,"retrogame_joypad") ||
                !SDL_IsGameController(i) ||
                mirror_reserved(SDL_JoystickGetDeviceInstanceID(i)))continue;
            mirror_pad=SDL_GameControllerOpen(i);
            if (mirror_pad)break;
        }
    }
    if (!mirror_pad)return;
    static const struct { SDL_GameControllerButton button; unsigned bit; } binds[]={
        {SDL_CONTROLLER_BUTTON_A,7},{SDL_CONTROLLER_BUTTON_B,6},
        {SDL_CONTROLLER_BUTTON_X,6},{SDL_CONTROLLER_BUTTON_Y,5},
        {SDL_CONTROLLER_BUTTON_START,4},{SDL_CONTROLLER_BUTTON_LEFTSHOULDER,13},
        {SDL_CONTROLLER_BUTTON_RIGHTSHOULDER,12},{SDL_CONTROLLER_BUTTON_DPAD_RIGHT,0},
        {SDL_CONTROLLER_BUTTON_DPAD_LEFT,1},{SDL_CONTROLLER_BUTTON_DPAD_DOWN,2},
        {SDL_CONTROLLER_BUTTON_DPAD_UP,3},
    };
    for(unsigned j=0;j<sizeof(binds)/sizeof(binds[0]);++j)
        if(SDL_GameControllerGetButton(mirror_pad,binds[j].button))
            keys->Value |= button_bits[binds[j].bit];
    if(SDL_GameControllerGetAxis(mirror_pad,SDL_CONTROLLER_AXIS_TRIGGERLEFT)>16000 ||
       SDL_GameControllerGetAxis(mirror_pad,SDL_CONTROLLER_AXIS_TRIGGERRIGHT)>16000)
        keys->Value |= button_bits[5];
    const int cx=SDL_GameControllerGetAxis(mirror_pad,SDL_CONTROLLER_AXIS_RIGHTX);
    const int cy=SDL_GameControllerGetAxis(mirror_pad,SDL_CONTROLLER_AXIS_RIGHTY);
    if(cx>16000)keys->Value |= button_bits[8];
    if(cx<-16000)keys->Value |= button_bits[9];
    if(cy>16000)keys->Value |= button_bits[10];
    if(cy<-16000)keys->Value |= button_bits[11];
    int x=mirror_axis(SDL_GameControllerGetAxis(mirror_pad,SDL_CONTROLLER_AXIS_LEFTX));
    int y=-mirror_axis(SDL_GameControllerGetAxis(mirror_pad,SDL_CONTROLLER_AXIS_LEFTY));
    int bx=keys->X_AXIS, by=keys->Y_AXIS;
    if(x*x+y*y>bx*bx+by*by){keys->X_AXIS=x;keys->Y_AXIS=y;}
}

