/* Included after the companion scanout helpers. SDL_ pump is run by the core's
 * emulation thread both during gameplay and inside the core's real pause loop. */
#include "pause-menu-state.h"
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/input.h>
#include <stdatomic.h>
#include <sys/epoll.h>
#include <sys/ioctl.h>
#include <unistd.h>

static atomic_int menu_scanout_ready;
static struct qmenu qmenu;
static int menu_ev = -1, menu_inputs[32], menu_count;
enum { MENU_STOP=6, MENU_PAUSE=7, MENU_RESUME=8, MENU_QUERY=9, MENU_STATE=1,
       MENU_RUNNING=2, MENU_PAUSED=3 };
typedef int (*menu_core_command)(int, int, void *);
static menu_core_command menu_core;
static void *menu_core_handle;
static unsigned menu_callers_seen;
static void *menu_callers[8];
static int menu_flag(void) {
    const char *v=getenv("AZEEZ_N64_PAUSE_MENU");
    return v && v[0]=='1' && !v[1];
}

static void menu_draw(void)
{
    const uint32_t ink=0xf3f7ff, accent=0x72dcff, muted=0xadc8de;
    rect(0,0,640,480,0x090f1b);
    rect(0,0,640,75,0x14243b);
    rect(0,75,640,2,accent);
    label(32,25,"N64 / PAUSED",3,ink);
    for (unsigned i=0;i<2;i++) {
        const unsigned y=124+96*i;
        rect(32,y,576,74,i==qmenu.selected?0x21486a:0x111f32);
        if(i==qmenu.selected)rect(32,y,4,74,accent);
        label(54,y+25,i?"QUIT TO LIBRARY":"RESUME GAME",3,ink);
    }
    label(32,345,"D-PAD: SELECT  A: CONFIRM",2,ink);
    label(32,389,"B OR MENU: RESUME",2,muted);
    card_mask();
}
static void menu_restore(void)
{
    if(getenv("AZEEZ_N64_CARD_TITLE")) {draw_card();card_mask();}
    else rect(0,0,640,480,0);
}

#define MENU_WORDS(n) (((n) / (sizeof(unsigned long)*8))+1)
static int menu_bit(const unsigned long *bits,unsigned code) {
    return (bits[code/(sizeof(unsigned long)*8)]>>(code%(sizeof(unsigned long)*8)))&1u;
}

static void menu_allow(unsigned long *bits,unsigned code) {
    bits[code/(sizeof(unsigned long)*8)]|=1ul<<(code%(sizeof(unsigned long)*8));
}

static const unsigned key_codes[]={BTN_MODE, KEY_F1, BTN_DPAD_UP, KEY_UP,
        BTN_DPAD_DOWN, KEY_DOWN, BTN_EAST, KEY_ENTER, BTN_SOUTH, KEY_BACKSPACE};

static void menu_close_input(void)
{
    if(menu_ev>=0)close(menu_ev);
    menu_ev=-1;
    for(int i=0;i<menu_count;i++)close(menu_inputs[i]);
    menu_count=0;
}

static int menu_input_init(void)
{
    menu_ev=epoll_create1(EPOLL_CLOEXEC);
    if(menu_ev<0)return 0;
    DIR *d=opendir("/dev/input");
    if(!d){menu_close_input();return 0;}
    int has_menu=0;
    struct dirent *ent;
    while(menu_count<32 && (ent=readdir(d))) {
        if(strncmp(ent->d_name,"event",5) || strspn(ent->d_name+5,"0123456789")!=strlen(ent->d_name+5))continue;
        int f=openat(dirfd(d),ent->d_name,O_RDONLY|O_NONBLOCK|O_CLOEXEC);
        if(f<0)continue;
        unsigned long cap[MENU_WORDS(KEY_MAX)]={0}, keys[MENU_WORDS(KEY_MAX)]={0};
        ioctl(f,EVIOCGBIT(EV_KEY,sizeof cap),cap);
        int any=0;
        for(unsigned j=0;j<sizeof key_codes/sizeof key_codes[0];j++) {
            const unsigned k=key_codes[j];
            if(menu_bit(cap,k)) {menu_allow(keys,k);any=1;}
        }
        unsigned long abs[MENU_WORDS(ABS_MAX)]={0};
        ioctl(f,EVIOCGBIT(EV_ABS,sizeof abs),abs);
        int hat=menu_bit(abs,ABS_HAT0Y);
        memset(abs,0,sizeof abs);
        menu_allow(abs,ABS_HAT0Y);
        if(!any&&!hat) {close(f);continue;}
        unsigned long types=(1ul<<EV_SYN)|(1ul<<EV_KEY)|(1ul<<EV_ABS);
        struct input_mask type_mask={0,sizeof types,(uintptr_t)&types};
        struct input_mask key_mask={EV_KEY,sizeof keys,(uintptr_t)keys};
        struct input_mask abs_mask={EV_ABS,sizeof abs,(uintptr_t)abs};
        ioctl(f,EVIOCSMASK,&type_mask);ioctl(f,EVIOCSMASK,&key_mask);ioctl(f,EVIOCSMASK,&abs_mask);
        struct epoll_event ep={.events=EPOLLIN,.data.fd=f};
        if(epoll_ctl(menu_ev,EPOLL_CTL_ADD,f,&ep)<0) {close(f);continue;}
        menu_inputs[menu_count++]=f;
        has_menu|=menu_bit(cap,BTN_MODE)||menu_bit(cap,KEY_F1);
    }
    closedir(d);
    if(!has_menu){menu_close_input();return 0;}
    return 1;
}
static int menu_load_api(void)
{
    /* The CLI may load its Core library RTLD_LOCAL. Use the already loaded
     * SONAME handle, never a second Core and never a new emulator process. */
    menu_core_handle=dlopen("libmupen64plus.so.2",RTLD_NOW|RTLD_NOLOAD);
    if(!menu_core_handle)
        menu_core_handle=dlopen("/usr/lib/azeez-n64/lib/libmupen64plus.so.2",RTLD_NOW|RTLD_NOLOAD);
    if(!menu_core_handle) return 0;
    menu_core=(menu_core_command)dlsym(menu_core_handle,"CoreDoCommand");
    return menu_core!=NULL;
}
static void menu_perform(enum qmenu_action act)
{
    int state=0;
    switch(act) {
    case QM_OPEN:
        if(menu_core(MENU_QUERY,MENU_STATE,&state)||state!=MENU_RUNNING ||
           menu_core(MENU_PAUSE,0,NULL))return;
        if(menu_core(MENU_QUERY,MENU_STATE,&state)||state!=MENU_PAUSED)return;
        qmenu=(struct qmenu){.open=1};
        menu_draw();
        break;
    case QM_REDRAW: menu_draw();break;
    case QM_RESUME:
    case QM_QUIT:
        /* M64CMD_STOP performs the normal save and shutdown path. */
        if(menu_core(act==QM_RESUME?MENU_RESUME:MENU_STOP,0,NULL))return;
        qmenu=(struct qmenu){0};
        menu_restore();
        break;
    default:break;
    }
}
static void menu_read(void)
{
    struct epoll_event ready[8];
    int n=epoll_wait(menu_ev,ready,8,0);
    const unsigned was_open=qmenu.open;
    for(int i=0;i<n;i++){
        const int f=ready[i].data.fd;
        if(ready[i].events&(EPOLLHUP|EPOLLERR)) {
            epoll_ctl(menu_ev,EPOLL_CTL_DEL,f,NULL);continue;
        }
        struct input_event e[32];
        ssize_t got=read(f,e,sizeof e);
        for(ssize_t j=0;j<got/(ssize_t)sizeof(*e);j++){
            if(qmenu.open!=was_open)continue; /* drain events queued before transition */
            if(e[j].type==EV_ABS && e[j].code==ABS_HAT0Y && e[j].value)
                menu_perform(qmenu_event(&qmenu,e[j].value<0?QM_UP:QM_DOWN,1));
            if(e[j].type!=EV_KEY||e[j].value>1)continue;
            switch(e[j].code){
            case BTN_MODE:case KEY_F1:menu_perform(qmenu_event(&qmenu,QM_MENU,e[j].value));break;
            case BTN_DPAD_UP:case KEY_UP:menu_perform(qmenu_event(&qmenu,QM_UP,e[j].value));break;
            case BTN_DPAD_DOWN:case KEY_DOWN:menu_perform(qmenu_event(&qmenu,QM_DOWN,e[j].value));break;
            case BTN_EAST:case KEY_ENTER:menu_perform(qmenu_event(&qmenu,QM_ACCEPT,e[j].value));break;
            case BTN_SOUTH:case KEY_BACKSPACE:menu_perform(qmenu_event(&qmenu,QM_BACK,e[j].value));break;
            }
        }
    }
}
void SDL_PumpEvents(void)
{
    static void (*real_pump)(void);
    static int init;
    if(!real_pump)real_pump=dlsym(RTLD_NEXT,"SDL_PumpEvents");
    if(real_pump)real_pump();
    if(!atomic_load_explicit(&menu_scanout_ready,memory_order_acquire))return;
    /* Run in the core rather than a concurrent client of CoreDoCommand. */
    void *caller=__builtin_extract_return_addr(__builtin_return_address(0));
    unsigned known=0;
    for(unsigned i=0;i<menu_callers_seen;i++)
        if(caller==menu_callers[i]){known=1;break;}
    if(!known){
        Dl_info info;
        if(!dladdr(caller,&info)||!info.dli_fname||
           !strstr(info.dli_fname,"libmupen64plus.so"))return;
        if(menu_callers_seen<sizeof menu_callers/sizeof menu_callers[0])
            menu_callers[menu_callers_seen++]=caller;
    }
    if(!init){
        if(!menu_load_api()||!menu_input_init()){
            init=-1;
            fprintf(stderr,"AZN64 menu: core or physical Menu input unavailable\n");
            return;
        }
        init=1;
        fprintf(stderr,"AZN64 menu: press Menu for pause controls\n");
    }
    if(init<0)return;
    if(qmenu.open){
        int state=0;
        if(menu_core(MENU_QUERY,MENU_STATE,&state)||state!=MENU_PAUSED) {
            qmenu=(struct qmenu){0};
            menu_restore();
        }
    }
    menu_read();
}
