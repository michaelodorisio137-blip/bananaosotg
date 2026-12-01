#include <SDL2/SDL.h>
#include <X11/keysym.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/time.h>
#include <poll.h>
#include <unistd.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
enum{W=640,H=480};
static uint32_t pixels[W*H];
static int fd,px=W/2,py=H/2,mask;
static int rd(void *v,size_t n){unsigned char *p=v;while(n){ssize_t k=read(fd,p,n);if(k<0&&errno==EINTR)continue;if(k<=0)return 0;p+=k;n-=k;}return 1;}
static int wr(const void *v,size_t n){const unsigned char *p=v;while(n){ssize_t k=send(fd,p,n,MSG_NOSIGNAL);if(k<0&&errno==EINTR)continue;if(k<=0)return 0;p+=k;n-=k;}return 1;}
static unsigned u16(const unsigned char*p){return(p[0]<<8)|p[1];}
static uint32_t u32(const unsigned char*p){return((uint32_t)p[0]<<24)|((uint32_t)p[1]<<16)|((uint32_t)p[2]<<8)|p[3];}
static void s16(unsigned char*p,unsigned n){p[0]=n>>8;p[1]=n;}
static void s32(unsigned char*p,uint32_t n){p[0]=n>>24;p[1]=n>>16;p[2]=n>>8;p[3]=n;}
static int skip(uint32_t n){unsigned char b[4096];if(n>1048576)return 0;while(n){unsigned k=n>sizeof b?sizeof b:n;if(!rd(b,k))return 0;n-=k;}return 1;}
static int req(int inc){unsigned char b[10]={3,inc};s16(b+6,W);s16(b+8,H);return wr(b,10);}
static int connect_local(const char*path){struct sockaddr_un a={.sun_family=AF_UNIX};if(strlen(path)>=sizeof a.sun_path)return 0;strcpy(a.sun_path,path);fd=socket(AF_UNIX,SOCK_STREAM,0);if(fd<0||connect(fd,(struct sockaddr*)&a,sizeof a))return 0;struct timeval t={5,0};setsockopt(fd,SOL_SOCKET,SO_RCVTIMEO,&t,sizeof t);setsockopt(fd,SOL_SOCKET,SO_SNDTIMEO,&t,sizeof t);
unsigned char b[256];if(!rd(b,12)||memcmp(b,"RFB 003.",8)||!wr("RFB 003.008\n",12)||!rd(b,1)||!b[0])return 0;unsigned n=b[0];if(!rd(b,n)||!memchr(b,1,n))return 0;b[0]=1;if(!wr(b,1)||!rd(b,4)||u32(b))return 0;b[0]=1;if(!wr(b,1)||!rd(b,24)||u16(b)!=W||u16(b+2)!=H||!skip(u32(b+20)))return 0;
unsigned char fmt[20]={0,0,0,0,32,24,0,1,0,255,0,255,0,255,16,8,0,0,0,0};unsigned char enc[8]={2,0,0,1,0,0,0,0};return wr(fmt,20)&&wr(enc,8)&&req(0);}
static int message(int*dirty){unsigned char b[12];if(!rd(b,1))return 0;if(b[0]==2)return 1;if(b[0]==3){if(!rd(b,7))return 0;return skip(u32(b+3));}if(b[0]!=0||!rd(b,3))return 0;unsigned n=u16(b+1);for(unsigned i=0;i<n;i++){if(!rd(b,12))return 0;unsigned x=u16(b),y=u16(b+2),w=u16(b+4),h=u16(b+6);if(u32(b+8)||x>W||y>H||w>W-x||h>H-y)return 0;for(unsigned j=0;j<h;j++)if(!rd(pixels+(y+j)*W+x,w*4))return 0;}*dirty=1;return req(1);}
static int key(uint32_t k,int down){unsigned char b[8]={4,down};if(!k)return 1;s32(b+4,k);return wr(b,8);}
static int point(int m){unsigned char b[6]={5,m};if(px<0)px=0;if(px>=W)px=W-1;if(py<0)py=0;if(py>=H)py=H-1;s16(b+2,px);s16(b+4,py);return wr(b,6);}
static uint32_t symbol(SDL_Keycode k){if(k>=32&&k<=126)return k;if(k>=SDLK_F1&&k<=SDLK_F12)return XK_F1+k-SDLK_F1;switch(k){
case SDLK_BACKSPACE:return XK_BackSpace;case SDLK_TAB:return XK_Tab;case SDLK_RETURN:return XK_Return;case SDLK_ESCAPE:return XK_Escape;case SDLK_DELETE:return XK_Delete;case SDLK_INSERT:return XK_Insert;case SDLK_HOME:return XK_Home;case SDLK_END:return XK_End;case SDLK_PAGEUP:return XK_Page_Up;case SDLK_PAGEDOWN:return XK_Page_Down;case SDLK_UP:return XK_Up;case SDLK_DOWN:return XK_Down;case SDLK_LEFT:return XK_Left;case SDLK_RIGHT:return XK_Right;case SDLK_LSHIFT:return XK_Shift_L;case SDLK_RSHIFT:return XK_Shift_R;case SDLK_LCTRL:return XK_Control_L;case SDLK_RCTRL:return XK_Control_R;case SDLK_LALT:return XK_Alt_L;case SDLK_RALT:return XK_Alt_R;case SDLK_LGUI:return XK_Super_L;case SDLK_RGUI:return XK_Super_R;case SDLK_CAPSLOCK:return XK_Caps_Lock;default:return 0;}}
static uint32_t padkey(unsigned b){switch(b){case SDL_CONTROLLER_BUTTON_DPAD_UP:return XK_Up;case SDL_CONTROLLER_BUTTON_DPAD_DOWN:return XK_Down;case SDL_CONTROLLER_BUTTON_DPAD_LEFT:return XK_Left;case SDL_CONTROLLER_BUTTON_DPAD_RIGHT:return XK_Right;case SDL_CONTROLLER_BUTTON_A:return XK_Return;case SDL_CONTROLLER_BUTTON_B:return XK_Escape;case SDL_CONTROLLER_BUTTON_X:return XK_F8;case SDL_CONTROLLER_BUTTON_Y:return XK_Tab;default:return 0;}}
int main(int argc,char**argv){if(argc<2)return 2;int browser=argc>2&&!strcmp(argv[2],"--smoke-browser");int smoke=browser||(argc>2&&!strcmp(argv[2],"--smoke"));if(!connect_local(argv[1])){fprintf(stderr,"Private desktop connection failed\n");return 1;}
SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY,"0");SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS,"1");if(SDL_Init(SDL_INIT_VIDEO|SDL_INIT_GAMECONTROLLER)){fprintf(stderr,"%s\n",SDL_GetError());return 1;}
int display=0;const char*top=getenv("BANANA_TOP");if(!top)top="DSI-2";for(int i=0;i<SDL_GetNumVideoDisplays();i++){const char*n=SDL_GetDisplayName(i);if(n&&strstr(n,top)){display=i;break;}}
SDL_Window*win=SDL_CreateWindow("AzeezOS Desktop",SDL_WINDOWPOS_CENTERED_DISPLAY(display),SDL_WINDOWPOS_CENTERED_DISPLAY(display),W,H,smoke?0:SDL_WINDOW_FULLSCREEN);if(!win)return 1;SDL_Renderer*r=SDL_CreateRenderer(win,-1,SDL_RENDERER_ACCELERATED);if(!r)r=SDL_CreateRenderer(win,-1,SDL_RENDERER_SOFTWARE);if(!r)return 1;SDL_RenderSetLogicalSize(r,W,H);SDL_Texture*tex=SDL_CreateTexture(r,SDL_PIXELFORMAT_XRGB8888,SDL_TEXTUREACCESS_STREAMING,W,H);if(!tex)return 1;
SDL_GameController*pad=NULL;for(int i=0;i<SDL_NumJoysticks();i++)if(SDL_IsGameController(i)){pad=SDL_GameControllerOpen(i);if(pad)break;}
int run=1,dirty=0,ok=1;Uint32 start=SDL_GetTicks(),lastFull=start;while(run&&ok){SDL_Event e;while(SDL_PollEvent(&e)){if(e.type==SDL_QUIT)run=0;
if(e.type==SDL_KEYDOWN||e.type==SDL_KEYUP){if(e.key.keysym.sym==SDLK_F12&&e.type==SDL_KEYDOWN)run=0;else ok&=key(symbol(e.key.keysym.sym),e.type==SDL_KEYDOWN);}
if(e.type==SDL_MOUSEMOTION){px=e.motion.x;py=e.motion.y;ok&=point(mask);}
if(e.type==SDL_MOUSEBUTTONDOWN||e.type==SDL_MOUSEBUTTONUP){px=e.button.x;py=e.button.y;int b=e.button.button==SDL_BUTTON_LEFT?1:e.button.button==SDL_BUTTON_MIDDLE?2:e.button.button==SDL_BUTTON_RIGHT?4:0;if(e.type==SDL_MOUSEBUTTONDOWN)mask|=b;else mask&=~b;ok&=point(mask);}
if(e.type==SDL_MOUSEWHEEL&&e.wheel.y){ok&=point(mask|(e.wheel.y>0?8:16));ok&=point(mask);}
if(e.type==SDL_CONTROLLERDEVICEADDED&&!pad&&SDL_IsGameController(e.cdevice.which))pad=SDL_GameControllerOpen(e.cdevice.which);
if(e.type==SDL_CONTROLLERDEVICEREMOVED&&pad&&SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(pad))==e.cdevice.which){SDL_GameControllerClose(pad);pad=NULL;}
if(e.type==SDL_CONTROLLERBUTTONDOWN||e.type==SDL_CONTROLLERBUTTONUP){ok&=key(padkey(e.cbutton.button),e.type==SDL_CONTROLLERBUTTONDOWN);if(e.cbutton.button==SDL_CONTROLLER_BUTTON_RIGHTSHOULDER){if(e.type==SDL_CONTROLLERBUTTONDOWN)mask|=1;else mask&=~1;ok&=point(mask);}if(pad&&SDL_GameControllerGetButton(pad,SDL_CONTROLLER_BUTTON_START)&&SDL_GameControllerGetButton(pad,SDL_CONTROLLER_BUTTON_BACK))run=0;}}
if(pad){int x=SDL_GameControllerGetAxis(pad,SDL_CONTROLLER_AXIS_LEFTX),y=SDL_GameControllerGetAxis(pad,SDL_CONTROLLER_AXIS_LEFTY);if(abs(x)>7000||abs(y)>7000){px+=x/5500;py+=y/5500;ok&=point(mask);}}
struct pollfd p={fd,POLLIN,0};int n=poll(&p,1,12);if(n<0&&errno!=EINTR)ok=0;else if(n>0){if(p.revents&POLLIN)ok&=message(&dirty);else ok=0;}if(dirty){SDL_UpdateTexture(tex,NULL,pixels,W*4);SDL_RenderClear(r);SDL_RenderCopy(r,tex,NULL,NULL);SDL_RenderPresent(r);dirty=0;if(smoke&&!browser)break;if(browser){unsigned green=0;for(unsigned i=0;i<W*H;i++)if((pixels[i]&0xffffffu)==0x00ff00u)green++;if(green>=10000){fprintf(stderr,"PASS: Firefox rendered local page through private RFB: %u green pixels\n",green);break;}}}if(browser&&SDL_GetTicks()-lastFull>=1000u){ok&=req(0);lastFull=SDL_GetTicks();}if(smoke&&SDL_GetTicks()-start>(browser?90000u:10000u)){fprintf(stderr,"Desktop smoke test timed out\n");ok=0;break;}}
if(pad)SDL_GameControllerClose(pad);SDL_DestroyTexture(tex);SDL_DestroyRenderer(r);SDL_DestroyWindow(win);SDL_Quit();close(fd);return ok?0:1;}
