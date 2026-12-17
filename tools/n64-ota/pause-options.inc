/* Browse typed configuration exported by the currently running Mupen Core.
 * Writable choices use a separate next-launch profile. Never save the core's
 * transient CLI overrides, change renderer state during a pause, or edit saves. */
#include <ctype.h>
enum { MO_INT=1, MO_FLOAT=2, MO_BOOL=3, MO_STRING=4, MO_ROWS=8 };
struct mo_edit { const char *group,*key,*short_name; };
static const struct mo_edit mo_edits[]={
    {"Video-GLideN64","bilinearMode","texture_bilinear"},
    {"Video-GLideN64","enableHalosRemoval","texture_remove_halos"},
    {"Video-GLideN64","FXAA","fxaa"},
    {"Video-GLideN64","EnableShadersStorage","shader_cache"},
    {"Video-GLideN64","EnableLOD","texture_lod"},
};
enum { MO_EDITS=sizeof mo_edits/sizeof mo_edits[0] };
struct mo_option { char name[128],value[192]; int editable; };
struct mo_group { char name[128]; };
static int (*mo_sections)(void *,void(*)(void *,const char *));
static int (*mo_open)(const char *,void **);
static int (*mo_params)(void *,void *,void(*)(void *,const char *,int));
static int (*mo_get)(void *,const char *,int,void *,int);
static const char *(*mo_help)(void *,const char *);
static struct mo_group *mo_groups;
static struct mo_option *mo_items;
static size_t mo_ng,mo_ni,mo_group,mo_pos;
static unsigned mo_page,mo_truncated;
static int mo_queued[MO_EDITS];
static const char *mo_notice;

static int mo_string(char *dst,size_t cap,const char *src)
{
    if (!cap || !src) return 0;
    size_t i;
    for(i=0;i+1<cap && src[i];i++) {
        unsigned char c=(unsigned char)src[i];
        dst[i]=c<32||c>126?' ':c;
    }
    dst[i]=0;
    return !src[i];
}
static int mo_bind(void *core)
{
    if(!core) return 0;
    mo_sections=dlsym(core,"ConfigListSections");
    mo_open=dlsym(core,"ConfigOpenSection");
    mo_params=dlsym(core,"ConfigListParameters");
    mo_get=dlsym(core,"ConfigGetParameter");
    mo_help=dlsym(core,"ConfigGetParameterHelp");
    return mo_sections && mo_open && mo_params && mo_get && mo_help;
}
static void mo_load(void)
{
    for(size_t i=0;i<MO_EDITS;i++) mo_queued[i]=-1;
    FILE *in=fopen("pause-settings.conf","r");
    if(!in) return;
    char line[96],key[72],tail;
    int val;
    for(unsigned n=0;n<64 && fgets(line,sizeof line,in);n++)
        if(sscanf(line,"%71[a-z_]=%d %c",key,&val,&tail)==2 && (val==0||val==1))
            for(size_t i=0;i<MO_EDITS;i++)
                if(!strcmp(key,mo_edits[i].short_name)) mo_queued[i]=val;
    fclose(in);
}
static int mo_save(void)
{
    char name[]=".pause-settings.XXXXXX";
    int fd=mkstemp(name);
    if(fd<0) return 0;
    FILE *out=fdopen(fd,"w");
    if(!out){close(fd);unlink(name);return 0;}
    int ok=1;
    for(size_t i=0;i<MO_EDITS;i++)
        if(mo_queued[i]>=0 && fprintf(out,"%s=%d\n",mo_edits[i].short_name,mo_queued[i])<0) ok=0;
    if(fflush(out)||fsync(fd)) ok=0;
    if(fclose(out))ok=0;
    if(ok && !rename(name,"pause-settings.conf"))return 1;
    unlink(name);
    return 0;
}
static void mo_capture_group(void *unused,const char *name)
{
    (void)unused;
    if(mo_ng>=256) {mo_truncated=1;return;}
    void *n=realloc(mo_groups,(mo_ng+1)*sizeof(*mo_groups));
    if(!n){mo_truncated=1;return;}
    mo_groups=n;
    if(mo_string(mo_groups[mo_ng].name,sizeof mo_groups[mo_ng].name,name)) ++mo_ng;
    else mo_truncated=1;
}
static void mo_capture_item(void *section,const char *name,int type)
{
    if(mo_ni>=2048){mo_truncated=1;return;}
    void *n=realloc(mo_items,(mo_ni+1)*sizeof(*mo_items));
    if(!n){mo_truncated=1;return;}
    mo_items=n;
    struct mo_option *e=&mo_items[mo_ni];
    if(!mo_string(e->name,sizeof e->name,name)){mo_truncated=1;return;}
    ++mo_ni;
    e->editable=-1;
    int iv=0;
    float fv=0;
    char str[192]={0};
    if((type==MO_BOOL || type==MO_INT) && !mo_get(section,name,type,&iv,sizeof iv)) {
        if(type==MO_BOOL) {
            for(size_t i=0;i<MO_EDITS;i++)
                if(!strcmp(mo_groups[mo_group].name,mo_edits[i].group) &&
                   !strcmp(name,mo_edits[i].key)) e->editable=(int)i;
            snprintf(e->value,sizeof e->value,"%s",iv?"On":"Off");
        } else snprintf(e->value,sizeof e->value,"%d",iv);
    } else if(type==MO_FLOAT && !mo_get(section,name,type,&fv,sizeof fv))
        snprintf(e->value,sizeof e->value,"%.5g",(double)fv);
    else if(type==MO_STRING && !mo_get(section,name,type,str,sizeof str)) {
        str[sizeof str-1]=0;
        mo_string(e->value,sizeof e->value,str[0]?str:"(empty)");
    } else snprintf(e->value,sizeof e->value,"Unavailable");
}
static int mo_enter(void)
{
    mo_page=1;mo_group=mo_pos=mo_ng=mo_ni=mo_truncated=0;mo_notice=NULL;
    mo_load();
    if(!mo_sections || mo_sections(NULL,mo_capture_group)) {
        mo_notice="CORE SETTINGS UNAVAILABLE";
        return 0;
    }
    return 1;
}
static void mo_open_group(void)
{
    if(mo_group>=mo_ng) return;
    mo_page=2;mo_pos=mo_ni=0;mo_notice=NULL;
    void *section=NULL;
    if(mo_open(mo_groups[mo_group].name,&section) ||
       mo_params(section,section,mo_capture_item)) mo_notice="SECTION UNAVAILABLE";
}
static void mo_toggle(void)
{
    if(mo_pos>=mo_ni) return;
    struct mo_option *e=&mo_items[mo_pos];
    const int k=e->editable;
    if(k<0) {
        void *section=NULL;
        mo_notice=(!mo_open(mo_groups[mo_group].name,&section))?mo_help(section,e->name):NULL;
        if(!mo_notice || !*mo_notice)mo_notice="VIEW ONLY - CORE MANAGED";
        return;
    }
    const int prior=mo_queued[k];
    mo_queued[k]=!(prior>=0?prior:(!strcmp(e->value,"On")));
    if(!mo_save()){
        mo_queued[k]=prior;
        mo_notice="COULD NOT SAVE";
    } else mo_notice="SAVED FOR NEXT LAUNCH";
}
static void mo_clear(void)
{
    free(mo_groups);free(mo_items);mo_items=NULL;mo_groups=NULL;
    mo_page=0;mo_ng=mo_ni=0;mo_notice=NULL;
}
