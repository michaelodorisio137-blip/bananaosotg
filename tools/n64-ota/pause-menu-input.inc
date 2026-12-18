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
#include <time.h>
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

#include "pause-options.inc"
#include "pause-cheats.inc"
#ifdef N64_PAUSE_HOST_TEST
static void gui_cover_load(void){}
static int gui_cover_available(void){return 0;}
static void gui_cover_blit(void){}
#else
#include "pause-cover.inc"
#endif
#include "n64-gui.inc"

static unsigned menu_tick;
static unsigned menu_transition;
static void menu_draw(void)
{
    const char *title="GAME PAUSED";
    if(mc_open)title="NINTENDO 64 CHEATS";
    if(mo_page==1)title="MUPEN64PLUS SETTINGS";
    if(mo_page==2 && mo_group<mo_ng)title=mo_groups[mo_group].name;
    gui_set_tick(menu_tick-menu_transition);
    const unsigned age=menu_tick-menu_transition;
    const unsigned row_offset=age<4?(4-age)*3:0;
    gui_header("MICHAEL64",title);
    if(mc_open){
        const unsigned first=mc_pos/MO_ROWS*MO_ROWS;
        for(unsigned i=first;i<first+MO_ROWS&&i<mc_count;i++)
            gui_row(100+38*(i-first)+row_offset,mc_entries[i].name,
                    mc_entries[i].enabled?"ON":"OFF",i==mc_pos,1);
        char page[40];
        snprintf(page,sizeof page,"%u / %u%s",mc_count?mc_pos+1:0,mc_count,
                 mc_skipped?" COMPATIBLE":"");
        gui_footer(mc_notice?mc_notice:"A: TOGGLE   B: BACK",page);
    } else if(!mo_page){
        const char *main_labels[]={"RESUME GAME","QUIT TO LIBRARY","SETTINGS","CHEATS"};
        for(unsigned i=0;i<4;++i)
            gui_row(110+64*i+row_offset,main_labels[i],"",i==qmenu.selected,1);
        gui_footer("A: SELECT   B: RESUME","D-PAD: MOVE");
    } else {
        const size_t selected=mo_page==1?mo_group:mo_pos;
        const size_t count=mo_page==1?mo_ng:mo_ni;
        const size_t first=selected/MO_ROWS*MO_ROWS;
        for(size_t i=first;i<first+MO_ROWS && i<count;++i) {
            const unsigned y=100+38*(unsigned)(i-first)+row_offset;
            if(mo_page==1) gui_row(y,mo_groups[i].name,">",selected==i,1);
            else {
                struct mo_option *e=&mo_items[i];
                const int k=e->editable;
                const int edit=k>=0;
                const char *value=edit && mo_queued[k]>=0?
                    (mo_queued[k]?"On / next boot":"Off / next boot"):e->value;
                gui_row(y,e->name,value,selected==i,edit);
            }
        }
        char page[48];
        snprintf(page,sizeof page,"%zu / %zu%s",count?selected+1:0,count,mo_truncated?" PARTIAL":"");
        gui_footer(mo_notice?mo_notice:(mo_page==1?"A: OPEN   B: BACK":"A: CHANGE / INFO   B: BACK"),page);
    }
    card_mask();
}
static unsigned mo_buttons;
static enum qmenu_action menu_navigation(enum qmenu_key key,unsigned down)
{
    if(mc_open && key!=QM_MENU){
        if(key==QM_UP||key==QM_DOWN||key==QM_LEFT||key==QM_RIGHT){
            if(!down||!mc_count)return QM_NONE;
            const unsigned n=(key==QM_LEFT||key==QM_RIGHT)?MO_ROWS:1;
            if(key==QM_UP||key==QM_LEFT)mc_pos=mc_pos>n?mc_pos-n:0;
            else mc_pos=mc_pos+n<mc_count?mc_pos+n:mc_count-1;
            return QM_REDRAW;
        }
        const unsigned bit=key==QM_ACCEPT?1u:2u;
        if(down){mc_buttons|=bit;return QM_NONE;}
        if(!(mc_buttons&bit))return QM_NONE;
        mc_buttons=0;
        if(key==QM_BACK)mc_open=0;else mc_toggle();
        return QM_REDRAW;
    }
    if(!mo_page || key==QM_MENU)return qmenu_event(&qmenu,key,down);
    switch(key){
    case QM_UP: case QM_DOWN: case QM_LEFT: case QM_RIGHT: {
        if(!down)return QM_NONE;
        size_t *pos=mo_page==1?&mo_group:&mo_pos;
        const size_t count=mo_page==1?mo_ng:mo_ni;
        if(!count)return QM_NONE;
        const size_t n=(key==QM_LEFT || key==QM_RIGHT)?MO_ROWS:1;
        if(key==QM_LEFT || key==QM_UP)*pos=*pos>n?*pos-n:0;
        else *pos=*pos+n<count?*pos+n:count-1;
        mo_notice=NULL;
        return QM_REDRAW;
    }
    case QM_ACCEPT: case QM_BACK: {
        const unsigned bit=key==QM_ACCEPT?1u:2u;
        if(down){mo_buttons|=bit;return QM_NONE;}
        if(!(mo_buttons&bit))return QM_NONE;
        mo_buttons=0;
        if(key==QM_BACK){
            menu_transition=menu_tick;
            if(mo_page==2){mo_page=1;mo_notice=NULL;}
            else mo_clear();
        } else if(mo_page==1){menu_transition=menu_tick;mo_open_group();}
        else mo_toggle();
        return QM_REDRAW;
    }
    default:return QM_NONE;
    }
}
static void menu_restore(void)
{
#ifdef N64_PAUSE_HOST_TEST
    if(getenv("AZEEZ_N64_CARD_TITLE")) {draw_card();card_mask();}
    else rect(0,0,640,480,0);
#else
    draw_idle_card();
#endif
}

#define MENU_WORDS(n) (((n) / (sizeof(unsigned long)*8))+1)
static int menu_bit(const unsigned long *bits,unsigned code) {
    return (bits[code/(sizeof(unsigned long)*8)]>>(code%(sizeof(unsigned long)*8)))&1u;
}

static void menu_allow(unsigned long *bits,unsigned code) {
    bits[code/(sizeof(unsigned long)*8)]|=1ul<<(code%(sizeof(unsigned long)*8));
}

static const unsigned key_codes[]={BTN_MODE, KEY_F1, BTN_DPAD_UP, KEY_UP,
        BTN_DPAD_DOWN, KEY_DOWN, BTN_DPAD_LEFT, KEY_LEFT, BTN_DPAD_RIGHT, KEY_RIGHT, BTN_EAST, KEY_ENTER, BTN_SOUTH, KEY_BACKSPACE};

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
    (void)mo_bind(menu_core_handle);
    mc_bind(menu_core_handle);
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
        menu_transition=menu_tick;
        gui_cover_load();
        menu_draw();
        break;
    case QM_REDRAW: menu_draw();break;
    case QM_CHEATS: menu_transition=menu_tick;mc_enter();menu_draw();break;
    case QM_OPTIONS: menu_transition=menu_tick;mo_buttons=0;mo_enter();menu_draw();break;
    case QM_RESUME:
    case QM_QUIT:
        /* M64CMD_STOP performs the normal save and shutdown path. */
        if(menu_core(act==QM_RESUME?MENU_RESUME:MENU_STOP,0,NULL))return;
        qmenu=(struct qmenu){0};
        mo_clear();
        mc_open=mc_buttons=0;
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
                menu_perform(menu_navigation(e[j].value<0?QM_UP:QM_DOWN,1));
            if(e[j].type!=EV_KEY||e[j].value>1)continue;
            switch(e[j].code){
            case BTN_MODE:case KEY_F1:menu_perform(menu_navigation(QM_MENU,e[j].value));break;
            case BTN_DPAD_UP:case KEY_UP:menu_perform(menu_navigation(QM_UP,e[j].value));break;
            case BTN_DPAD_DOWN:case KEY_DOWN:menu_perform(menu_navigation(QM_DOWN,e[j].value));break;
            case BTN_DPAD_LEFT:case KEY_LEFT:menu_perform(menu_navigation(QM_LEFT,e[j].value));break;
            case BTN_DPAD_RIGHT:case KEY_RIGHT:menu_perform(menu_navigation(QM_RIGHT,e[j].value));break;
            case BTN_EAST:case KEY_ENTER:menu_perform(menu_navigation(QM_ACCEPT,e[j].value));break;
            case BTN_SOUTH:case KEY_BACKSPACE:menu_perform(menu_navigation(QM_BACK,e[j].value));break;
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
            mo_clear();
            mc_open=mc_buttons=0;
            menu_restore();
        }
    }
    menu_read();
    if(qmenu.open) {
        static unsigned last;
        struct timespec tp;
        if(!clock_gettime(CLOCK_MONOTONIC,&tp)){
            const unsigned tick=(unsigned)tp.tv_sec*10u+(unsigned)(tp.tv_nsec/100000000L);
            if(tick!=last){
                last=tick;
                if(menu_tick==0 || tick-menu_tick>5)menu_transition=tick;
                menu_tick=tick;menu_draw();
            }
        }
    }
}
