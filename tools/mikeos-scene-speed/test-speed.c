#include <assert.h>
#include "speed-probe.h"
int main(void){
 struct speed_probe p={0};
 assert(!sp_marker());assert(sp_begin(&p)==0&&!p.enabled);
 assert(!mkdir(SP_DIR,0700));
 FILE*f=fopen(SP_DIR "/speed-probe.enable","w");assert(f);assert(!fclose(f));assert(!chmod(SP_DIR "/speed-probe.enable",0600));
 p.poll=0;double t=sp_begin(&p);assert(t>0&&p.enabled);
 p.mode=240;p.expected=60;p.start=t-1.01;p.frames=59;p.advanced=59;
 sp_finish(&p,"speed-gameman.json",240,1,60,.003,.001,.001,.001,.001,.010,.016,t);
 f=fopen(SP_DIR "/speed-gameman.json","r");assert(f);char b[2048];assert(fgets(b,sizeof b,f));fclose(f);assert(strstr(b,"\"frames\":60")&&strstr(b,"\"advanced\":60")&&strstr(b,"\"mode\":240"));puts(b);
 unlink(SP_DIR "/speed-probe.enable");p.poll=0;assert(sp_begin(&p)==0&&!p.enabled);unlink(SP_DIR "/speed-gameman.json");rmdir(SP_DIR);puts("PASS opt-in marker, bounded numeric frame report, stop-on-disconnect");
}
