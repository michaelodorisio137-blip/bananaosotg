/* Read existing libretro database, never enable an entry without a tap. */
#ifndef MICHAELBOY_CHEAT_DB_H
#define MICHAELBOY_CHEAT_DB_H
#include "session-tools.h"
#include <dirent.h>
enum { MB_DB_ROWS=512, MB_DB_CODES=8, MB_DB_FILE_MAX=1024*1024 };
struct mb_db_row {char label[96];char code[MB_DB_CODES][10];unsigned count;};
struct mb_db {struct mb_db_row rows[MB_DB_ROWS];unsigned count;bool loaded;};
static bool mb_db_codes(const char*raw,struct mb_db_row*r){
 char buf[128];if(strlen(raw)>=sizeof buf)return false;strcpy(buf,raw);r->count=0;
 /* Libretro Game Genie uses XXX+XXX+XXX to delimit one patch. */
 size_t n=strlen(buf);if(n==7||n==11){bool groups=true;for(size_t j=0;j<n;j++)if((j%4==3)?buf[j]!='+':!isxdigit((unsigned char)buf[j]))groups=false;
  if(groups){for(size_t j=0;j<n;j++)if(buf[j]=='+')buf[j]='-';}
 }
 char*ctx=NULL,*p=strtok_r(buf,"+",&ctx);
 while(p){
  if(r->count>=MB_DB_CODES||!mb_code(p,r->code[r->count]))return false;
  /* Check Genie address decoding now; refuse non-ROM addresses. */
  const char*c=r->code[r->count];size_t z=strlen(c);
  if(z==6||z==9){unsigned address;char x[5];memcpy(x,c+2,4);x[4]=0;address=(unsigned)strtoul(x,NULL,16);address=((address>>4)|(address<<12))&0xffff;address^=0xf000;if(address>0x7fff)return false;}
  r->count++;p=strtok_r(NULL,"+",&ctx);
 }
 return r->count>0;
}
static char* mb_trim(char*s){
 while(isspace((unsigned char)*s))s++;size_t n=strlen(s);while(n&&isspace((unsigned char)s[n-1]))s[--n]=0;
 if(n>=2&&s[0]=='"'&&s[n-1]=='"'){s[n-1]=0;s++;}
 return s;
}
static bool mb_db_match(const char*name,const char*stem){
 size_t n=strlen(stem);if(strncmp(name,stem,n))return false;
 const char*s=name+n;
 return !strcmp(s,".cht")||!strcmp(s," (Game Genie).cht")||!strcmp(s," (GameShark).cht")||!strcmp(s," (GB Compatible).cht");
}
static void mb_db_file(struct mb_db*d,const char*path){
 size_t len;uint8_t*raw=mb_read(path,MB_DB_FILE_MAX,&len);if(!raw)return;
 struct rawrow{char desc[96],code[128];bool bad;}*rr=calloc(MB_DB_ROWS,sizeof *rr);if(!rr){free(raw);return;}
 char*ctx=NULL,*ln;unsigned n=0;bool declares=false;
 for(ln=strtok_r((char*)raw,"\n",&ctx);ln;ln=strtok_r(NULL,"\n",&ctx)){
  char*eq=strchr(ln,'=');if(!eq)continue;*eq=0;char*k=mb_trim(ln),*v=mb_trim(eq+1);
  if(!strcmp(k,"cheats")){char*end;unsigned long num=strtoul(v,&end,10);if(!*end&&num>0&&num<=MB_DB_ROWS){n=num;declares=true;}continue;}
  if(strncmp(k,"cheat",5)||!isdigit((unsigned char)k[5]))continue;
  char*end;unsigned long i=strtoul(k+5,&end,10);if(i>=MB_DB_ROWS)continue;
  if(!strcmp(end,"_desc"))snprintf(rr[i].desc,sizeof rr[i].desc,"%s",v);
  else if(!strcmp(end,"_code")){if(strlen(v)>=sizeof rr[i].code)rr[i].bad=true;else strcpy(rr[i].code,v);}
  else if(!strcmp(end,"_handler")&&strcmp(v,"0"))rr[i].bad=true;
 }
 if(declares)for(unsigned i=0;i<n&&d->count<MB_DB_ROWS;i++){
  struct mb_db_row row={0};if(rr[i].bad||!mb_db_codes(rr[i].code,&row))continue;
  snprintf(row.label,sizeof row.label,"%s",rr[i].desc[0]?rr[i].desc:row.code[0]);
  bool duplicate=false;for(unsigned j=0;j<d->count;j++)if(row.count==d->rows[j].count&&!memcmp(row.code,d->rows[j].code,sizeof row.code)){duplicate=true;break;}
  if(!duplicate)d->rows[d->count++]=row;
 }
 free(rr);free(raw);
}
static void mb_db_open(struct mb_db*d,const char*root,const char*rom,unsigned rev){
 if(d->loaded)return;d->loaded=true;
 const char*name=strrchr(rom,'/');name=name?name+1:rom;char stem[512];size_t n=strlen(name);
 if(n>=sizeof stem||n<4)return;memcpy(stem,name,n+1);char*ext=strrchr(stem,'.');if(!ext)return;*ext=0;
 /* The filename must identify the ROM version, not just its title.
  * For nonzero header revisions require the matching explicit suffix. */
 char*rs=strstr(stem," (Rev ");if(rs){char*end;unsigned long actual=strtoul(rs+6,&end,10);if(*end!=')'||actual!=rev)return;}
 else if(rev){n=strlen(stem);if(n+16>=sizeof stem)return;snprintf(stem+n,sizeof stem-n," (Rev %u)",rev);}
 const char*folders[]={"Nintendo - Game Boy","Nintendo - Game Boy Color"};
 for(unsigned i=0;i<2;i++){
  char folder[4096];int z=snprintf(folder,sizeof folder,"%s/%s",root,folders[i]);if(z<0||z>=(int)sizeof folder)continue;
  DIR*dir=opendir(folder);if(!dir)continue;struct dirent*e;
  while((e=readdir(dir))){if(!mb_db_match(e->d_name,stem))continue;char path[4096];z=snprintf(path,sizeof path,"%s/%s",folder,e->d_name);if(z>=0&&z<(int)sizeof path)mb_db_file(d,path);}
  closedir(dir);
 }
}
static bool mb_db_add(struct mb_tools*t,GB_gameboy_t*g,const struct mb_db_row*r){
 if(!t->ready||!r->count||r->count>MB_DB_CODES)return false;struct mb_tools old=*t;
 for(unsigned i=0;i<r->count;i++){unsigned j=0;for(;j<t->count;j++)if(!strcmp(t->code[j].code,r->code[i]))break;
  if(j==t->count){if(t->count>=MB_CHEATS_MAX){*t=old;return false;}strcpy(t->code[j].code,r->code[i]);t->count++;}
  t->code[j].enabled=true;
 }
 t->enabled=true;return mb_commit(t,g,&old);
}
#endif
