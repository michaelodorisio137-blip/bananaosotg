from pathlib import Path
import sys,shutil
root=Path(sys.argv[1]); here=Path(__file__).resolve().parent
shutil.copy(here/'wide-scene.h',root/'wide-scene.h')
p=root/'auto-scene.h'
s=p.read_text()
def rep(a,b):
 global s
 assert s.count(a)==1,(a,s.count(a));s=s.replace(a,b,1)
rep('static bool asEnabled=true,asActive;', 'static bool asEnabled=false,asActive;')
rep('static void asReset(void){asActive=false;', '#include "wide-scene.h"\nstatic void asReset(void){wsReset();asActive=false;')
rep('bool azAutoScenePrepare(void){','static bool azMetaScenePrepare(void){')
# Only reset the metatile state when this detector fails; preserve direct map tracking.
rep('static void asReset(void){wsReset();asActive=false;', 'static void asMetaReset(void){asActive=false;')
rep('void azAutoSceneInit(struct GBA*g){asG=g;asReset();}', 'static void asReset(void){asMetaReset();wsReset();}\nvoid azAutoSceneInit(struct GBA*g){asG=g;asReset();}')
a=s.index('static bool azMetaScenePrepare(void)')
b=s.index('bool azAutoSceneActive(void)',a)
s=s[:a]+s[a:b].replace('asReset();','asMetaReset();')+s[b:]
rep('bool azAutoSceneActive(void){return asActive;}', '''bool azAutoScenePrepare(void){
 if(!asEnabled||!asG){asReset();return false;}
 /* A locked direct map is cheaper to validate than restarting discovery. */
 if(wsConfirm){asActive=wsPrepare(asG);return asActive;}
 if(azMetaScenePrepare()){wsReset();return true;}
 if(asConfirm)return false;
 asActive=wsPrepare(asG);return asActive;
}
bool azAutoSceneActive(void){return asActive;}''')
rep('if(!asActive)return -1;const uint8_t*e=', 'if(!asActive)return -1;if(wsActive)return wsIndex(asG,x,y);const uint8_t*e=')
# Existing DKC-shaped decompressed tables use 3x3 metatiles. Recognize
# 2x2/4x4 tables by the same independent art and native map proof.
rep('unsigned at,p,n,m;} AST;', 'unsigned at,p,n,m,span;} AST;')
rep('int x,y;} ASC;', 'int x,y;unsigned span;} ASC;')
rep('static bool asSame(ASC a,ASC b){return ', 'static unsigned asSpan(ASC c){return c.span?c.span:3;}\nstatic bool asSame(ASC a,ASC b){return asSpan(a)==asSpan(b)&&')
rep('if(x<0||y<0||x>=(int)c.w*24||y>=(int)c.h*24)return false;unsigned mid=as16(e+c.map+4+2*((unsigned)y/24*c.w+(unsigned)x/24));if(mid>=c.n)return false;unsigned q=mid*9+((unsigned)y/8%3)*3+(unsigned)x/8%3;*t=as16(e+c.tab+2+2*q);*a=e[c.tab+2+18*c.n+q];', 'unsigned span=asSpan(c),side=span*8,area=span*span;if(x<0||y<0||x>=(int)(c.w*side)||y>=(int)(c.h*side))return false;unsigned mid=as16(e+c.map+4+2*((unsigned)y/side*c.w+(unsigned)x/side));if(mid>=c.n)return false;unsigned q=mid*area+((unsigned)y/8%span)*span+(unsigned)x/8%span;*t=as16(e+c.tab+2+2*q);*a=e[c.tab+2+2*area*c.n+q];')
rep('c.x+239>=(int)c.w*24||c.y+159>=(int)c.h*24', 'c.x+239>=(int)(c.w*asSpan(c)*8)||c.y+159>=(int)(c.h*asSpan(c)*8)')
rep('unsigned n=w&0x3fff;if(n>=30&&n<=4096&&a+2+27*n<=AS_E){unsigned mx=0,k=0;for(;k<9*n;k++){if(!budget--)return false;unsigned q=as16(e+a+2+2*k);if(q>=4096||(e[a+2+18*n+k]&3))break;if(q>mx)mx=q;}if(k==9*n&&mx>=40){if(nt==AS_MAXC)return false;t[nt++]=(AST){p[j].at,a,n,mx};}}}', 'unsigned n=w&0x3fff;for(unsigned span=2;span<=4;span++){unsigned area=span*span;if(n>=30&&n<=4096&&a+2+3*area*n<=AS_E){unsigned mx=0,k=0;for(;k<area*n;k++){if(!budget--)return false;unsigned q=as16(e+a+2+2*k);if(q>=4096||(e[a+2+2*area*n+k]&3))break;if(q>mx)mx=q;}if(k==area*n&&mx>=40){if(nt==AS_MAXC)return false;t[nt++]=(AST){p[j].at,a,n,mx,span};}}}}')
rep('t[k].n,t[k].m,0,0};for(int y=(int)sy;y+159<(int)c.h*24;y+=256)for(int x=(int)sx;x+239<(int)c.w*24;x+=256)', 't[k].n,t[k].m,0,0,t[k].span};for(int y=(int)sy;y+159<(int)(c.h*asSpan(c)*8);y+=256)for(int x=(int)sx;x+239<(int)(c.w*asSpan(c)*8);x+=256)')
rep('if(x1>=(int)c.w*24)x1=c.w*24-1;if(y1>=(int)c.h*24)y1=c.h*24-1;', 'if(x1>=(int)(c.w*asSpan(c)*8))x1=c.w*asSpan(c)*8-1;if(y1>=(int)(c.h*asSpan(c)*8))y1=c.h*asSpan(c)*8-1;')
p.write_text(s)
# The UI reports actual detector status rather than giving a misleading On message.
p=root/'t2mgba.c';s=p.read_text()
rep('azAutoSceneEnabled()?"Auto Scene On":"Auto Scene Off"', 'azAutoSceneEnabled()?"Scene Layout On":"Scene Layout Off"')
rep('label(433,297,2,"Auto Scene",0xdcecff);','label(433,297,2,azAutoSceneEnabled()?(azDkcWorldActive()?"Active":"Searching"):"Disabled",0xdcecff);')
# Refresh the visible status when the proof appears/disappears.
rep('if(advance){c->runFrame(c);spRun=sp_stamp(&speed);azDkcCapture(c);azTraceTick();mp_tick(c);}double b=now();double sp1=sp_stamp(&speed);','if(advance){c->runFrame(c);spRun=sp_stamp(&speed);azDkcCapture(c);azTraceTick();mp_tick(c);}static bool lastSceneActive;bool sceneActive=azDkcWorldActive();if(sceneActive!=lastSceneActive){panel_dirty=1;lastSceneActive=sceneActive;}double b=now();double sp1=sp_stamp(&speed);')
p.write_text(s)
# A single opt-in governs the known and generic world providers. The original
# native renderer and ordinary live-VRAM exterior remain on when disabled.
p=root/'dkc-world.h';s=p.read_text()
rep('bool azDkcWorldPrepare(void){if(azKnownDkcPrepare())', 'bool azDkcWorldPrepare(void){if(!azAutoSceneEnabled()){azDkcActive=false;asReset();return false;}if(azKnownDkcPrepare())')
rep('bool azDkcWorldActive(void){return azKnownDkcActive()||azAutoSceneActive();}', 'bool azDkcWorldActive(void){return azAutoSceneEnabled()&&(azKnownDkcActive()||azAutoSceneActive());}')
rep('int azDkcWorldIndex(int x,int y){return ', 'int azDkcWorldIndex(int x,int y){if(!azAutoSceneEnabled())return -1;return ')
rep('const uint8_t* azDkcWorldImage(void){return ', 'const uint8_t* azDkcWorldImage(void){if(!azAutoSceneEnabled())return NULL;return ')
rep('return azDkcActive&&!affine', 'return azAutoSceneEnabled()&&azDkcActive&&!affine')
p.write_text(s)
print('PASS guarded flat world map fallback integrated')
