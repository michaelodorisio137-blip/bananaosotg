/* Lazy, session-only Mupen64Plus cheat controls. The existing shared stock
 * mupencheat.txt supplies CRC1 + CRC2 + country keyed GameShark records. */
#define MC_COUNT 160
#define MC_CODES 48
#define MC_RAM_BYTES 0x400000u
struct mc_code { uint32_t address; int value; };
struct mc_entry {
    char name[96];
    struct mc_code codes[MC_CODES];
    unsigned count, added, enabled;
};
static struct mc_entry mc_entries[MC_COUNT];
static unsigned mc_count, mc_skipped, mc_open, mc_loaded, mc_pos, mc_buttons;
static const char *mc_notice;
static int (*mc_add)(const char *, struct mc_code *, int);
static int (*mc_enable)(const char *, int);
static const char *(*mc_shared)(const char *);

static void mc_bind(void *core)
{
    mc_add=dlsym(core,"CoreAddCheat");
    mc_enable=dlsym(core,"CoreCheatEnabled");
    mc_shared=dlsym(core,"ConfigGetSharedDataFilepath");
}
static unsigned mc_crc(const unsigned char *p)
{
    return ((unsigned)p[0]<<24)|((unsigned)p[1]<<16)|((unsigned)p[2]<<8)|p[3];
}
static int mc_fixed_hex(const char *p, unsigned n, unsigned *out)
{
    unsigned v=0;
    for(unsigned i=0;i<n;i++){
        const unsigned c=(unsigned char)p[i];
        unsigned d;
        if(c>='0'&&c<='9')d=c-'0';
        else if(c>='a'&&c<='f')d=c-'a'+10;
        else if(c>='A'&&c<='F')d=c-'A'+10;
        else return 0;
        v=(v<<4)|d;
    }
    *out=v;return 1;
}
static int mc_code_valid(unsigned a,unsigned increment)
{
    const unsigned op=a>>24;
    if(op!=0x80&&op!=0x81&&op!=0xa0&&op!=0xa1&&op!=0xd0&&op!=0xd1&&op!=0xd2&&op!=0xd3)
        return 0;
    if(((a&0xffffffu)+increment)>=MC_RAM_BYTES) return 0;
    return !(op&1u)||!((a|increment)&1u);
}
static int mc_entry_valid(const struct mc_entry *e)
{
    unsigned writes=0, if_pending=0, expanded=0;
    for(unsigned i=0;i<e->count;i++){
        const unsigned a=e->codes[i].address, op=a>>24;
        if((a&0xffff0000u)==0x50000000u){
            const unsigned n=(a>>8)&255u, stride=a&255u;
            if(if_pending||!n||i+1>=e->count||n>256-expanded) return 0;
            ++i;const unsigned target=e->codes[i].address, target_op=target>>24;
            if(target_op!=0x80&&target_op!=0x81&&target_op!=0xa0&&target_op!=0xa1) return 0;
            if(!mc_code_valid(target,0)||!mc_code_valid(target,(n-1)*stride)||
                ((target_op&1u)&&n>1&&(stride&1u)))return 0;
            expanded+=n;writes+=n;
        }else{
            if(++expanded>256||!mc_code_valid(a,0)) return 0;
            if(op>=0xd0) if_pending=1;
            else { writes++;if_pending=0; }
        }
    }
    return writes>0&&!if_pending;
}
static void mc_store(const struct mc_entry *e,int bad)
{
    if(!e->name[0])return;
    if(bad||!mc_entry_valid(e)||mc_count==MC_COUNT){mc_skipped++;return;}
    mc_entries[mc_count++]=*e;
}
static int mc_section(const char *s,unsigned crc1,unsigned crc2,unsigned country)
{
    unsigned a,b,c;
    const size_t n=strlen(s);
    return (n==21||n==22)&&s[8]=='-'&&s[17]=='-'&&s[18]=='C'&&s[19]==':'&&
           mc_fixed_hex(s,8,&a)&&mc_fixed_hex(s+9,8,&b)&&mc_fixed_hex(s+20,(unsigned)n-20,&c)&&
           a==crc1&&b==crc2&&c==country;
}
static int mc_parse(FILE *f,const unsigned char *head)
{
    char line[1024];
    size_t bytes=0;
    unsigned sections=0;
    int in=0,bad=0;
    struct mc_entry e={0};
    while(fgets(line,sizeof line,f)){
        const size_t len=strlen(line);
        bytes+=len;
        /* Entire file bounded; fail closed on I/O errors or duplicate revision keys. */
        if(bytes>4u*1024u*1024u) return 0;
        if(len==sizeof line-1&&line[len-1]!='\n'){
            if(in&&e.name[0])bad=1;
            int c;
            while((c=fgetc(f))!=EOF&&c!='\n')if(++bytes>4u*1024u*1024u)return 0;
            continue;
        }
        char *s=line;
        while(*s==' '||*s=='\t')s++;
        s[strcspn(s,"\r\n")]='\0';
        size_t tail=strlen(s);
        while(tail&&(s[tail-1]==' '||s[tail-1]=='\t'))s[--tail]='\0';
        if(!strncmp(s,"crc ",4)){
            if(in)mc_store(&e,bad);
            e=(struct mc_entry){0};bad=0;
            in=mc_section(s+4,mc_crc(head+16),mc_crc(head+20),head[62]);
            if(in&&++sections>1)return 0;
        }else if(in&&!strncmp(s,"cn ",3)){
            mc_store(&e,bad);e=(struct mc_entry){0};bad=0;
            unsigned i=0;
            for(;s[i+3]&&i<sizeof e.name-1;i++){
                unsigned char c=(unsigned char)s[i+3];e.name[i]=c<32||c>126?'?':(char)c;
            }
        }else if(in&&e.name[0]&&*s&&strncmp(s,"//",2)&&strncmp(s,"cd ",3)){
            unsigned address,value;
            if(tail!=13||s[8]!=' '||!mc_fixed_hex(s,8,&address)||!mc_fixed_hex(s+9,4,&value)||
               e.count==MC_CODES)bad=1;
            else e.codes[e.count++]=(struct mc_code){address,(int)value};
        }
    }
    if(in)mc_store(&e,bad);
    return !ferror(f);
}
static void mc_enter(void)
{
    mc_open=1;mc_pos=0;mc_buttons=0;
    if(mc_loaded)return;
    mc_loaded=1;
    unsigned char head[64]={0};
    if(!mc_add||!mc_enable||!mc_shared||!menu_core||menu_core(3,sizeof head,head)||
       mc_crc(head)!=0x80371240u){
        mc_notice="CHEATS NOT AVAILABLE FOR THIS TITLE";return;
    }
    const char *path=mc_shared("mupencheat.txt");
    FILE *f=path?fopen(path,"r"):NULL;
    if(!f){mc_notice="CHEAT DATABASE NOT FOUND";return;}
    if(!mc_parse(f,head)){mc_count=0;mc_notice="CHEAT DATABASE UNREADABLE";}
    fclose(f);
    if(!mc_count&&!mc_notice)mc_notice="NO SUPPORTED CODES FOR THIS REVISION";
}
static void mc_toggle(void)
{
    if(mc_pos>=mc_count)return;
    int state=0;
    if(menu_core(MENU_QUERY,MENU_STATE,&state)||state!=MENU_PAUSED)return;
    struct mc_entry *e=&mc_entries[mc_pos];
    char key[40];
    snprintf(key,sizeof key,"MikeOS.m64p.cheat.%u",mc_pos);
    const int err=e->added?mc_enable(key,!e->enabled):mc_add(key,e->codes,(int)e->count);
    if(err){mc_notice="CORE REJECTED CODE";return;}
    e->added=1;e->enabled=!e->enabled;mc_notice=NULL;
}
