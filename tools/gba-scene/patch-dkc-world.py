from pathlib import Path
import sys,shutil
root=Path(sys.argv[1]);here=Path(__file__).resolve().parent
shutil.copy(here/'dkc-world.h',root/'dkc-world.h')
def replace(p,old,new):
 s=p.read_text();assert s.count(old)==1,(str(p),old,s.count(old));p.write_text(s.replace(old,new,1))
f=root/'t2mgba.c'
replace(f,'#include "az-polygon-raster.h"','#include "az-polygon-raster.h"\n#include "dkc-world.h"')
replace(f,'    azDkcCaptureInit(c);','    azDkcCaptureInit(c);\n    azDkcWorldInit((struct GBA*)c->board);')
replace(f,'done:\n    if(ctx&&w','done:\n    azDkcWorldClose();\n    if(ctx&&w')
f=root/'src/gba/renderers/video-software.c'
replace(f,'static int azSwAffineHistory','extern bool azDkcWorldPrepare(void);\nextern int azDkcWorldIndex(int,int);\nstatic int azSwAffineHistory')
replace(f,'    if(live==0){\n        memset(azSwAffineValid','    if(live==0){\n        azDkcWorldPrepare();\n        memset(azSwAffineValid')
replace(f,'    if(mode==0||(mode==1&&b->index<2)){','    if(mode==0||(mode==1&&b->index<2)){\n        if(mode==0&&b->index==0){int n=azDkcWorldIndex(x,y);if(n>=0){if(!n)return false;*color=r->normalPalette[n];return true;}}')
f=root/'src/gba/renderers/gl.c'
replace(f,'static GLuint azExtFbo,','extern bool azDkcWorldPrepare(void);\nextern bool azDkcWorldActive(void);\nextern const uint8_t* azDkcWorldImage(void);\nstatic GLuint azDkcWorldTex;static GLint azDkcWorldValidLoc;\nstatic GLuint azExtFbo,')
replace(f,'"uniform isampler2D azWindow;\\n"','"uniform isampler2D azWindow;\\n"\n"uniform usampler2D azDkcMap;\\n"\n"uniform int azDkcMapValid;\\n"')
replace(f,'"    if(text) {\\n"','"    if(azDkcMapValid!=0 && i==0 && mode==0) {\\n"\n"        ivec2 xy=ivec2(floor(pos))+ivec2(40);\\n"\n"        if(any(lessThan(xy,ivec2(0))) || any(greaterThanEqual(xy,ivec2(320,240))))return false;\\n"\n"        int n=int(texelFetch(azDkcMap,xy,0).r);if(n==0)return false;c=palette(n,y);return true;\\n"\n"    }\\n"\n"    if(text) {\\n"')
replace(f,'    glUniform1i(glGetUniformLocation(azExtProgram,"azWindow"),4);','''    glUniform1i(glGetUniformLocation(azExtProgram,"azWindow"),4);
    glUniform1i(glGetUniformLocation(azExtProgram,"azDkcMap"),5);
    azDkcWorldValidLoc=glGetUniformLocation(azExtProgram,"azDkcMapValid");
    glGenTextures(1,&azDkcWorldTex);glBindTexture(GL_TEXTURE_2D,azDkcWorldTex);
    glTexStorage2D(GL_TEXTURE_2D,1,GL_R8UI,320,240);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);''')
replace(f,'    azExtObjTex=0;','    azExtObjTex=0;\n    if(azDkcWorldTex)glDeleteTextures(1,&azDkcWorldTex);azDkcWorldTex=0;')
replace(f,'    glDrawArrays(GL_TRIANGLES,0,azDualPanels?30:24);','''    glActiveTexture(GL_TEXTURE5);glBindTexture(GL_TEXTURE_2D,azDkcWorldTex);
    if(first==0 && azDkcWorldActive()){
        const uint8_t*pic=azDkcWorldImage();
        if(pic)glTexSubImage2D(GL_TEXTURE_2D,0,0,0,320,240,GL_RED_INTEGER,GL_UNSIGNED_BYTE,pic);
    }
    glUniform1i(azDkcWorldValidLoc,azDkcWorldActive());
    glDrawArrays(GL_TRIANGLES,0,azDualPanels?30:24);''')
for f in [root/'src/gba/renderers/video-software.c',root/'src/gba/renderers/gl.c']:
 replace(f,'static void azObjRow(uint16_t *dst,','extern bool azDkcWorldSideObj(int,int,int,int,int,int);\nstatic void azObjRow(uint16_t *dst,')
 replace(f,'        if(sx>=240 || sx+bw<=0 || sy>=160 || sy+bh<=0 || y<sy || y>=sy+bh)continue;',
 '''        bool genuineSide=azDkcWorldSideObj(affine,GBAObjAttributesCGetPriority(o.c),sx,sy,bw,bh);
        if((!genuineSide&&(sx>=240||sx+bw<=0||sy>=160||sy+bh<=0))||y<sy||y>=sy+bh)continue;''')
f=root/'src/gba/renderers/gl.c'
replace(f,'    int objFlags=-1;','    if(first==0)azDkcWorldPrepare();\n    int objFlags=-1;')
replace(f,'static void azAffineEdgeRise(', '''int azDkcSceneShaderSelfTest(void){
    azExteriorInit();
    int ok=azExtProgram&&azExtFbo&&azDkcWorldTex&&azDkcWorldValidLoc>=0;
    azExteriorDeinit();
    return ok;
}
static void azAffineEdgeRise(''')
f=root/'t2mgba.c'
replace(f,'    if(argc==2&&!strcmp(argv[1],"--version"))', '''    if(argc==2&&!strcmp(argv[1],"--scene-shader-selftest")){
        extern int azDkcSceneShaderSelfTest(void);
        SDL_Window* win=NULL;SDL_GLContext testctx=NULL;int ok=0;
        if(!SDL_Init(SDL_INIT_VIDEO)){
            SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK,SDL_GL_CONTEXT_PROFILE_ES);
            SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION,3);
            SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION,0);
            win=SDL_CreateWindow("Scene shader test",0,0,320,240,SDL_WINDOW_OPENGL|SDL_WINDOW_HIDDEN);
            if(win)testctx=SDL_GL_CreateContext(win);
            if(testctx)ok=azDkcSceneShaderSelfTest();
            if(testctx)SDL_GL_DeleteContext(testctx);
            if(win)SDL_DestroyWindow(win);SDL_Quit();
        }
        fprintf(stderr,"GBA scene shader: %s\\n",ok?"PASS":"FAIL");
        return ok?0:1;
    }
    if(argc==2&&!strcmp(argv[1],"--version"))''')
print('PASS exact source patch, software and GLES3 game-world paths')
