import sys
from pathlib import Path
p=Path(sys.argv[1])/'tools/t2mgba.c'
s=p.read_text()
def rep(a,b):
    global s
    assert s.count(a)==1,(a,s.count(a))
    s=s.replace(a,b,1)
rep('static int panel_dirty=1,fast_forward=0,screen_filter=0;', '''static int panel_dirty=1,fast_forward=0,screen_filter=0;
static struct { float x,y; double t; } waves[4];
static unsigned wave_next;
static double overlay_touch, last_tap=-1, drag_time;
static int tap_x,tap_y, rewind_held;
static unsigned rewind_count, rewind_next;
static unsigned char* rewind_mem;
static size_t rewind_stride;
enum { REWIND_STATES=120, REWIND_PERIOD=6 };''')
rep('static GLuint scanout_program,scanout_vao,control_program,control_vao;',
'''static GLuint scanout_program,scanout_vao,control_program,control_vao,control_fbo,control_tex;''')
rep('uniform int maskOnly;out vec4 color;', 'uniform int maskOnly;uniform int reflection;uniform int overlay;uniform float waterTime;uniform sampler2D controls;uniform vec4 waves[4];out vec4 color;')
rep('ivec2 p=ivec2(gl_FragCoord.xy)/(3-rasterScale);', 'vec2 v=gl_FragCoord.xy;if(reflection!=0){v.x+=sin(v.y*0.024+waterTime)*1.2;for(int i=0;i<4;i++){vec2 d=v-waves[i].xy;float r=length(d),t=waves[i].z;if(t>=0.0&&t<1.2){float a=r-235.0*t;v+=d/max(r,1.0)*sin(a*0.19)*exp(-abs(a)*0.035)*(1.2-t)*8.0;}}v=clamp(vec2(v.x,480.0-v.y),vec2(0),vec2(639,479));}ivec2 p=ivec2(v)/(3-rasterScale);')
rep('color.rgb*=gain;}', 'color.rgb*=gain;if(reflection!=0){float edge=smoothstep(0.0,1.0,gl_FragCoord.y/480.0);color.rgb*=mix(0.74,0.96,edge)*vec3(0.96,0.995,1.02);if(overlay!=0){vec4 hud=texelFetch(controls,q,0);if(hud.a>0.99){float phase=float(q.x)*0.014;hud.rgb=0.70+0.30*cos(phase+vec3(0.0,2.0944,4.1888));}color.rgb=mix(color.rgb,hud.rgb,hud.a);}}}')
rep('static void present(GLuint tex,SDL_Window* w,GLuint vao,int panel){',
'''static void present(GLuint tex,SDL_Window* w,GLuint vao,int mirror){''')
rep('glUniform1i(glGetUniformLocation(scanout_program,"panelIndex"),panel);',
'''glUniform1i(glGetUniformLocation(scanout_program,"panelIndex"),0);
    glUniform1i(glGetUniformLocation(scanout_program,"reflection"),mirror);
    glUniform1i(glGetUniformLocation(scanout_program,"overlay"),mirror&&control_menu_open);
    if(mirror){
        GLfloat uniforms[16];double t=now();
        for(unsigned i=0;i<4;i++){
            uniforms[4*i]=waves[i].x; uniforms[4*i+1]=waves[i].y;
            uniforms[4*i+2]=waves[i].t>0?(float)(t-waves[i].t):2.0f; uniforms[4*i+3]=0;
        }
        glUniform4fv(glGetUniformLocation(scanout_program,"waves[0]"),4,uniforms);
        glUniform1f(glGetUniformLocation(scanout_program,"waterTime"),(float)fmod(t*1.7,6.283185307));
        glUniform1i(glGetUniformLocation(scanout_program,"controls"),2);
        glActiveTexture(GL_TEXTURE2);glBindSampler(2,0);glBindTexture(GL_TEXTURE_2D,control_tex);
    }''')
rep('glClearColor(((rgb>>16)&255)/255.0f,((rgb>>8)&255)/255.0f,(rgb&255)/255.0f,1);','glClearColor(((rgb>>16)&255)/255.0f,((rgb>>8)&255)/255.0f,(rgb&255)/255.0f,(rgb==0x243447||rgb==0x285b88)?0.71f:1.0f);')
rep('static void control_draw(SDL_Window* win){','static void control_draw(void){')
rep('glBindFramebuffer(GL_FRAMEBUFFER,0);glViewport(0,0,640,480);glColorMask(1,1,1,1);','glBindFramebuffer(GL_FRAMEBUFFER,control_fbo);glViewport(0,0,640,480);glColorMask(1,1,1,1);')
a=s.index('    rect(0,0,640,480,0x101923);'); b=s.index('    tile(504,8',a)
s=s[:a]+'''    glScissor(0,0,640,480);glClearColor(0,0,0,0);glClear(GL_COLOR_BUFFER_BIT);
    label(16,12,3,"MICHAELADVANCE",0xdcecff);
'''+s[b:]
a=s.index('display_controls:');b=s.index('static void toggle_control_menu',a)
s=s[:a]+'''    if(panel_tab==0&&rewind_mem)tile(16,365,608,58,"HOLD TO REWIND",rewind_held);
    glDisable(GL_SCISSOR_TEST);
    panel_dirty=0;
}
'''+s[b:]
rep('control_menu_open^=1;', 'control_menu_open^=1;overlay_touch=now();rewind_held=0;')
rep('static void control_touch(struct mCore* c,const char* save,int x,int y){', '''static int overlay_double_tap(double t,int x,int y){
    return last_tap>=0&&t>=last_tap&&t-last_tap<=0.35&&abs(x-tap_x)<=40&&abs(y-tap_y)<=40;
}
static void overlay_activity(double t){overlay_touch=t;}
static int overlay_expired(double t){return control_menu_open&&!rewind_held&&t-overlay_touch>=5.0;}
static void control_touch(struct mCore* c,const char* save,int x,int y){''')
rep('    if(!control_menu_open){toggle_control_menu();return;}',
'''    const double t=now();
    if(!control_menu_open){
        if(overlay_double_tap(t,x,y)){last_tap=-1;toggle_control_menu();return;}
        last_tap=t;tap_x=x;tap_y=y;
        waves[wave_next%4].x=x;waves[wave_next%4].y=480-y;waves[wave_next++%4].t=t;
        return;
    }
    overlay_activity(t);
    if(panel_tab==0&&rewind_mem&&x>=16&&x<624&&y>=365&&y<423){rewind_held=1;panel_dirty=1;return;}''')
rep('/* Independent UI context: no game texture sharing, no cross-context fences. */\n        SDL_GL_SetAttribute(SDL_GL_SHARE_WITH_CURRENT_CONTEXT,0);','/* The guest texture is shared; the bottom VAO/FBO are context-local. */\n        SDL_GL_SetAttribute(SDL_GL_SHARE_WITH_CURRENT_CONTEXT,1);')
a=s.index('                if(screen_filter){\n                    if(scanout_init()');b=s.index('\n            }',a)
s=s[:a]+'''                if(scanout_init()){control_program=scanout_program;control_vao=scanout_vao;}
                scanout_program=scanout_vao=0;
                glGenTextures(1,&control_tex);glBindTexture(GL_TEXTURE_2D,control_tex);
                glTexStorage2D(GL_TEXTURE_2D,1,GL_RGBA8,640,480);
                glGenFramebuffers(1,&control_fbo);glBindFramebuffer(GL_FRAMEBUFFER,control_fbo);
                glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,control_tex,0);
                if(!control_program||glCheckFramebufferStatus(GL_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE){
                    SDL_GL_DeleteContext(second_ctx);second_ctx=NULL;
                }'''+s[b:]
rep('    int previous_ff=fast_forward;',
'''    int previous_ff=fast_forward,was_rewinding=0;

    unsigned rewind_tick=0;
    rewind_stride=c->stateSize(c);
    if(second&&rewind_stride>0&&rewind_stride<=1024*1024)rewind_mem=malloc(rewind_stride*REWIND_STATES);''')
rep('            if(second&&e.type==SDL_WINDOWEVENT',
'''            if(rewind_held&&(e.type==SDL_FINGERUP||
                (e.type==SDL_MOUSEBUTTONUP&&e.button.button==SDL_BUTTON_LEFT)||
                (e.type==SDL_WINDOWEVENT&&e.window.event==SDL_WINDOWEVENT_FOCUS_LOST))){
                rewind_held=0;overlay_touch=now();panel_dirty=1;
            }
            if(second&&e.type==SDL_FINGERMOTION&&(e.tfinger.windowID==SDL_GetWindowID(second)||
                (!e.tfinger.windowID&&SDL_GetMouseFocus()==second))){
                double t=now();if(control_menu_open)overlay_activity(t);
                else if(t-drag_time>0.075){drag_time=t;waves[wave_next%4].x=e.tfinger.x*640.0f;
                    waves[wave_next%4].y=(1-e.tfinger.y)*480.0f;waves[wave_next++%4].t=t;}
            }
            if(second&&e.type==SDL_WINDOWEVENT''')
rep('        double a=now();c->runFrame(c);azDkcCapture(c);azTraceTick();double b=now();',
'''        if(overlay_expired(now()))toggle_control_menu();
        if(rewind_held!=was_rewinding){SDL_ClearQueuedAudio(audio);if(stream)SDL_AudioStreamClear(stream);was_rewinding=rewind_held;}
        if(bottom_done){glWaitSync(bottom_done,0,GL_TIMEOUT_IGNORED);glDeleteSync(bottom_done);bottom_done=NULL;}
        double a=now();int advance=!rewind_held;
        if(rewind_mem){
            if(rewind_held&&rewind_count){
                rewind_next=(rewind_next+REWIND_STATES-1)%REWIND_STATES;
                --rewind_count;advance=c->loadState(c,rewind_mem+rewind_stride*rewind_next);
            }else if(!rewind_held&&rewind_tick++%REWIND_PERIOD==0&&
                c->saveState(c,rewind_mem+rewind_stride*rewind_next)){
                rewind_next=(rewind_next+1)%REWIND_STATES;if(rewind_count<REWIND_STATES)++rewind_count;
            }
        }
        if(advance){c->runFrame(c);azDkcCapture(c);azTraceTick();}double b=now();''')
rep('            status(ok?(x<320?"STATE SAVED":"STATE LOADED"):', '            if(ok&&x>=320)rewind_count=rewind_next=0;\n            status(ok?(x<320?"STATE SAVED":"STATE LOADED"):')
rep('        if(second&&panel_dirty){','        if(second){\n            GLsync top_ready=glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE,0);\n            glFlush();')
rep('            }else control_draw(second);','''            }else{
                if(top_ready)glWaitSync(top_ready,0,GL_TIMEOUT_IGNORED);
                if(panel_dirty&&control_menu_open)control_draw();
                GLuint program=scanout_program;scanout_program=control_program;
                present(tex,second,control_vao,1);scanout_program=program;
                bottom_done=glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE,0);glFlush();
            }
            if(SDL_GL_MakeCurrent(w,ctx)){rc=1;break;}
            if(top_ready)glDeleteSync(top_ready);''')
rep('            if(top_ready)glDeleteSync(top_ready);\n            if(SDL_GL_MakeCurrent(w,ctx)){rc=1;break;}','            if(top_ready)glDeleteSync(top_ready);')
rep('if(fast_forward)continue;if(SDL_AudioStreamPut','if(fast_forward||rewind_held)continue;if(SDL_AudioStreamPut')
rep('    GLuint tex=0,fbo=0;unsigned rate=0;', '    GLuint tex=0,fbo=0;unsigned rate=0;GLsync bottom_done=NULL;')
rep('done:\n    azTraceStop();core=NULL;','done:\n    if(bottom_done&&ctx&&w&&!SDL_GL_MakeCurrent(w,ctx))glDeleteSync(bottom_done);\n    azTraceStop();core=NULL;free(rewind_mem);\n    if(second_ctx&&second&&!SDL_GL_MakeCurrent(second,second_ctx)){\n        glDeleteFramebuffers(1,&control_fbo);glDeleteTextures(1,&control_tex);\n        glDeleteVertexArrays(1,&control_vao);glDeleteProgram(control_program);\n    }')
# Filename-derived automatic bundled fallback is not identity-safe. Existing manually pinned
# or sidecar files remain a user override, untouched; catalog lookup still uses exact ROM CRC.
rep('    seed=getenv("T2MGBA_CHEAT_NAME_SEED");\n    if(seed&&*seed&&cheat_try(seed,1)>0)return;\n','')
rep('static int cheat_recovered;', r"""static int cheat_recovered;
static char cheat_identity_path[4096];
static int gba_cheat_key(char* out,size_t n,const unsigned char* header,uint32_t crc){
    if(header[0xb2]!=0x96)return 0;
    for(unsigned i=0xac;i<0xb0;++i)
        if(!((header[i]>='A'&&header[i]<='Z')||(header[i]>='0'&&header[i]<='9')))return 0;
    static const char hex[]="0123456789ABCDEF";
    char title[25];for(unsigned i=0;i<12;++i){
        title[2*i]=hex[header[0xa0+i]>>4];title[2*i+1]=hex[header[0xa0+i]&15];
    }
    title[24]=0;
    int k=snprintf(out,n,"%.4s-%s-r%02X-%08X",(const char*)header+0xac,title,
        (unsigned)header[0xbc],(unsigned)crc);
    return k>=0&&(size_t)k<n;
}
static void gba_cheat_identity(struct mCore* c){
    const char* dir=getenv("T2MGBA_CHEAT_ID_DIR");
    if(!dir||!*dir)return;
    unsigned char header[0xbd]={0};
    for(unsigned i=0xa0;i<sizeof header;++i)header[i]=c->busRead8(c,0x08000000+i);
    uint32_t crc=0;c->checksum(c,&crc,mCHECKSUM_CRC32);
    char key[64];if(!gba_cheat_key(key,sizeof key,header,crc))return;
    const int k=snprintf(cheat_identity_path,sizeof cheat_identity_path,"%s/%s.cht",dir,key);
    if(k<0||(size_t)k>=sizeof cheat_identity_path)cheat_identity_path[0]=0;
    else fprintf(stderr,"GBA cheats ROM identity: %s\n",key);
}
""")
# Identity-specific filename for automatic profiles; existing explicitly pinned files keep precedence.
rep('static int cheat_path(char* path,size_t n,const char* save){',
    'static char cheat_identity_path[4096];\nstatic int cheat_path(char* path,size_t n,const char* save){\n'
    '    if(cheat_identity_path[0])return file_path(path,n,cheat_identity_path,"");')
s=s.replace('static int cheat_recovered;\nstatic char cheat_identity_path[4096];','static int cheat_recovered;',1)
rep('    cheat_load(c,argv[2]);','    gba_cheat_identity(c);\n    cheat_load(c,argv[2]);')
rep('    const bool native_cheat=cheat_fixture', r"""    unsigned char header[0xbd]={0};
    memcpy(header+0xa0,"TEST GAME   ",12);memcpy(header+0xac,"ABCE",4);header[0xb2]=0x96;
    char identity[64],other[64];
    bool keyed=gba_cheat_key(identity,sizeof identity,header,0x12345678)&&
        !strcmp(identity,"ABCE-544553542047414D45202020-r00-12345678");
    header[0xbc]++;
    keyed&=gba_cheat_key(other,sizeof other,header,0x12345678)&&strcmp(identity,other);
    header[0xbc]--;header[0xaf]='P';
    keyed&=gba_cheat_key(other,sizeof other,header,0x12345678)&&strcmp(identity,other);
    header[0xaf]='E';header[0xa0]='Z';
    keyed&=gba_cheat_key(other,sizeof other,header,0x12345678)&&strcmp(identity,other);
    header[0xa0]='T';
    keyed&=gba_cheat_key(other,sizeof other,header,0x87654321)&&strcmp(identity,other);
    const size_t nstate=c->stateSize(c);void* state=malloc(nstate);
    bool rewind_ok=state&&nstate;
    if(rewind_ok){
        c->busWrite16(c,0x03000000,0x1234);c->runFrame(c);
        rewind_ok=c->saveState(c,state);
        c->busWrite16(c,0x03000000,0xbeef);c->runFrame(c);
        rewind_ok=rewind_ok&&c->loadState(c,state)&&c->busRead16(c,0x03000000)==0x1234;
        c->runFrame(c);
        rewind_ok=rewind_ok&&c->busRead16(c,0x03000000)==0x1234;
    }
    free(state);
    last_tap=1.0;tap_x=320;tap_y=240;control_menu_open=1;overlay_touch=1.0;
    const int timers=overlay_double_tap(1.2,328,235)&&!overlay_double_tap(1.4,320,240)&&
        !overlay_double_tap(1.1,50,50)&&!overlay_expired(5.999)&&overlay_expired(6.0);
    overlay_activity(5.9);const int reset_timer=!overlay_expired(10.899)&&overlay_expired(10.9);
    rewind_held=1;ok &= timers&&reset_timer&&!overlay_expired(11.0);
    fprintf(stderr,"GBA five-second overlay timeout, touch reset and double tap: %s\\n",timers&&reset_timer?"PASS":"FAIL");
    rewind_held=control_menu_open=0;ok &= keyed&&rewind_ok;
    fprintf(stderr,"GBA header+CRC identity and native rewind state round-trip: %s\n",keyed&&rewind_ok?"PASS":"FAIL");
    const bool native_cheat=cheat_fixture""")
# Blur only reflected scene pixels. Re-use the exact native LCD/exterior source routing
# for every tap, including across the 480p LCD/exterior boundary.
a=s.index('out vec4 color;void main(){ivec2 q=')
b=s.index('ivec2 p=ivec2(v)/(3-rasterScale);',a)
c=s.index('color.rgb*=gain;',b)
sample=s[b+len('ivec2 p=ivec2(v)/(3-rasterScale);'):c]
assert sample.startswith('if(rasterScale==1)') and sample.count('color=')==4
lookup='out vec4 color;vec4 sceneAt(vec2 v){ivec2 p=ivec2(clamp(v,vec2(0.0),vec2(639.0,479.0)))/(3-rasterScale);vec4 src;'+sample.replace('color=','src=')+'return src;}'
main=s[a+len('out vec4 color;'):b]
s=s[:a]+lookup+main+('color=sceneAt(v);if(reflection!=0){'
    'color=color*0.40+(sceneAt(v+vec2(6.0,0.0))+sceneAt(v-vec2(6.0,0.0))'
    '+sceneAt(v+vec2(0.0,6.0))+sceneAt(v-vec2(0.0,6.0)))*0.15;}')+s[c:]
# Opaque pixels in the cached HUD encode the glyph mask; decorations use fixed alpha.
rep('(rgb==0x243447||rgb==0x285b88)?0.71f:1.0f', '(rgb==0x243447||rgb==0x285b88)?0.71f:rgb==0x05060d?0.48f:rgb==0x0b1020?0.96f:1.0f')
rep('static void label(int x,int y,int scale,const char* str,unsigned rgb){', '''static void glyph_rect(int x,int y,int w,int h,unsigned rgb,int phase){
    if(phase==0)rect(x+2,y+3,w+2,h+2,0x05060d);
    else if(phase==1)rect(x-1,y-1,w+2,h+2,0x0b1020);
    else rect(x,y,w,h,rgb);
}
static void label_pass(int x,int y,int scale,const char* str,unsigned rgb,int phase){''')
a=s.index('static void label_pass')
b=s.index('static void tile(',a)
s=s[:a]+s[a:b].replace('rect(','glyph_rect(').replace(',rgb);',',rgb,phase);')+'''static void label(int x,int y,int scale,const char* str,unsigned rgb){
    for(int phase=0;phase<3;phase++)label_pass(x,y,scale,str,rgb,phase);
}
'''+s[b:]
rep('    rect(x,y,w,h,active?0x285b88:0x243447);','''    rect(x+2,y+3,w,h,0x05060d);
    rect(x-1,y-1,w+2,h+2,0x0b1020);
    rect(x,y,w,h,active?0x285b88:0x243447);''')

rep('static void label_pass(', '''static const unsigned char lower_glyphs[26][7]={
 {0,0,14,1,15,17,15},
 {16,16,22,25,17,17,30},
 {0,0,14,17,16,17,14},
 {1,1,13,19,17,17,15},
 {0,0,14,17,31,16,14},
 {6,9,8,28,8,8,8},
 {0,0,15,17,15,1,14},
 {16,16,22,25,17,17,17},
 {4,0,12,4,4,4,14},
 {2,0,6,2,2,18,12},
 {16,16,18,20,24,20,18},
 {12,4,4,4,4,4,14},
 {0,0,26,21,21,17,17},
 {0,0,22,25,17,17,17},
 {0,0,14,17,17,17,14},
 {0,0,30,17,30,16,16},
 {0,0,15,17,15,1,1},
 {0,0,22,25,16,16,16},
 {0,0,15,16,14,1,30},
 {8,8,28,8,8,9,6},
 {0,0,17,17,17,19,13},
 {0,0,17,17,17,10,4},
 {0,0,17,17,21,21,10},
 {0,0,17,10,4,10,17},
 {0,0,17,17,15,1,14},
 {0,0,31,2,4,8,31}
};
static const unsigned char* glyph_for(unsigned char ch){
    if(ch>='a'&&ch<='z')return lower_glyphs[ch-'a'];
    if(ch>='A'&&ch<='Z')return glyphs[ch-'A'];
    if(ch>='0'&&ch<='9')return glyphs[ch-'0'+26];
    return NULL;
}
static void label_pass(''')
rep("        int ch=toupper((unsigned char)*str),i=ch>='A'&&ch<='Z'?ch-'A':ch>='0'&&ch<='9'?ch-'0'+26:-1;",
    "        unsigned char ch=(unsigned char)*str;const unsigned char* bits=glyph_for(ch);")
rep("if(i>=0){for(int r=0;r<7;r++)for(int b=0;b<5;b++)if(glyphs[i][r]&(16>>b))glyph_rect(",
    "if(bits){for(int r=0;r<7;r++)for(int b=0;b<5;b++)if(bits[r]&(16>>b))glyph_rect(")
rep('    label(x+12,y+(h-21)/2,3,str,0xffffff);','    label(x+10,y+(h-14)/2,2,str,0xffffff);')
rep('label(16,12,3,"MICHAELADVANCE",0xdcecff);','label(16,12,2,"MichaelAdvance",0xdcecff);')
for old,new in {
    "CLOSE":"Close","CONTROLS":"Controls","STATES":"States","CHEATS":"Cheats","LAYERS":"Layers",
    "BACKGROUND 0":"Background 0","BACKGROUND 1":"Background 1","BACKGROUND 2":"Background 2","BACKGROUND 3":"Background 3",
    "SPRITES":"Sprites","ON":"On","EXTEND":"Extend","OFF":"Off","SHOW ALL":"Show all",
    "ON: LCD  EXTEND: LCD + MARGIN":"On: LCD  Extend: LCD + margin",
    "FAST FORWARD 2X ON":"Fast forward 2x on","FAST FORWARD OFF":"Fast forward off",
    "AFFINE BILINEAR":"Affine bilinear","AFFINE NEAREST":"Affine nearest",
    "SYSTEM STYLE: LCD GRID":"System style: LCD grid","SYSTEM STYLE: SCANLINES":"System style: scanlines","SYSTEM STYLE: CLEAN":"System style: clean",
    "SLOT %d":"Slot %d","SAVE STATE":"Save state","LOAD STATE":"Load state","NO CHEATS INSTALLED":"No cheats installed",
    "CHEAT":"Cheat","PREVIOUS":"Previous","NEXT":"Next","HOLD TO REWIND":"Hold to rewind",
}.items():
    a=s.index('static void control_draw(void)')
    b=s.index('static void toggle_control_menu',a)
    s=s[:a]+s[a:b].replace('"'+old+'"','"'+new+'"')+s[b:]
rep('label(18,130,3,"No cheats installed"', 'label(18,130,2,"No cheats installed"')
rep('    const bool native_cheat=cheat_fixture', '''    bool mixed_font=true;
    for(unsigned i=0;i<26;++i) {
        const unsigned char *lower=glyph_for('a'+i),*upper=glyph_for('A'+i);
        mixed_font &= lower && upper && memcmp(lower,upper,7)!=0;
    }
    mixed_font &= 10+12*(sizeof("Controls")-1)+4<=144 &&
        10+12*(sizeof("Fast forward 2x on")-1)+4<=608 &&
        10+12*(sizeof("Hold to rewind")-1)+4<=608;
    ok &= mixed_font;
    fprintf(stderr,"GBA mixed-case menu glyph and tile fit test: %s\\n",mixed_font?"PASS":"FAIL");
    const bool native_cheat=cheat_fixture''')

rep('static void tile(int x,int y,int w,int h,const char* str,int active){', '''static int corner_inset(int row,int radius){
    int dy=2*(radius-row)-1;
    for(int i=0;i<radius;++i){
        int dx=2*(radius-i)-1;
        if(dx*dx+dy*dy<=4*radius*radius)return i;
    }
    return radius;
}
static void round_rect(int x,int y,int w,int h,int radius,unsigned rgb){
    rect(x,y+radius,w,h-2*radius,rgb);
    for(int i=0;i<radius;++i){
        int inset=corner_inset(i,radius);
        rect(x+inset,y+i,w-2*inset,1,rgb);
        rect(x+inset,y+h-1-i,w-2*inset,1,rgb);
    }
}
static void tile(int x,int y,int w,int h,const char* str,int active){''')
rep('''    rect(x+2,y+3,w,h,0x05060d);
    rect(x-1,y-1,w+2,h+2,0x0b1020);
    rect(x,y,w,h,active?0x285b88:0x243447);''','''    round_rect(x+2,y+3,w,h,8,0x05060d);
    round_rect(x-1,y-1,w+2,h+2,9,0x0b1020);
    round_rect(x,y,w,h,8,active?0x2468ac:0x163f73);''')
rep('(rgb==0x243447||rgb==0x285b88)?0.71f','(rgb==0x163f73||rgb==0x2468ac)?0.66f')
rep('    ok &= mixed_font;', '''    const bool corners=corner_inset(0,8)>0&&corner_inset(7,8)==0&&
        corner_inset(0,9)>corner_inset(2,9);
    ok &= mixed_font&&corners;''')

# Rewind is opt-in per game, using the existing emulator settings file.
rep('static unsigned rewind_count, rewind_next;', 'static unsigned rewind_count, rewind_next, rewind_tick;\nstatic int rewind_enabled;')
rep('PREF_EXTEND=32','PREF_EXTEND=32, PREF_REWIND=64')
rep('        else if(!strcmp(key,"slot")&&v>=1&&v<=9){slot=v;prefs_flags|=PREF_SLOT;}',
    '        else if(!strcmp(key,"slot")&&v>=1&&v<=9){slot=v;prefs_flags|=PREF_SLOT;}\n'
    '        else if(!strcmp(key,"rewind")&&v<=1){rewind_enabled=v;prefs_flags|=PREF_REWIND;}')
rep('!strcmp(k,"extended_layers")))continue;', '!strcmp(k,"extended_layers")||!strcmp(k,"rewind")))continue;')
rep('    if(flags&PREF_SLOT)ok &= fprintf(f,"slot = %d\\n",slot)>=0;',
    '    if(flags&PREF_SLOT)ok &= fprintf(f,"slot = %d\\n",slot)>=0;\n'
    '    if(flags&PREF_REWIND)ok &= fprintf(f,"rewind = %d\\n",rewind_enabled)>=0;')
rep('static int overlay_double_tap(', '''static int configure_rewind(struct mCore* c,int enable){
    if(!enable){
        free(rewind_mem);rewind_mem=NULL;
        rewind_stride=rewind_tick=rewind_count=rewind_next=rewind_held=0;rewind_enabled=0;
        return 1;
    }
    if(rewind_mem)return 1;
    const size_t size=c->stateSize(c);
    if(!size||size>1024*1024)return 0;
    unsigned char* ring=malloc(size*REWIND_STATES);
    if(!ring)return 0;
    rewind_mem=ring;rewind_stride=size;rewind_enabled=1;
    return 1;
}
static int rewind_step(struct mCore* c){
    if(!rewind_mem)return 1;
    if(rewind_held){
        if(!rewind_count)return 0;
        rewind_next=(rewind_next+REWIND_STATES-1)%REWIND_STATES;
        --rewind_count;
        return c->loadState(c,rewind_mem+rewind_stride*rewind_next);
    }
    if(rewind_tick++%REWIND_PERIOD==0&&c->saveState(c,rewind_mem+rewind_stride*rewind_next)){
        rewind_next=(rewind_next+1)%REWIND_STATES;
        if(rewind_count<REWIND_STATES)++rewind_count;
    }
    return 1;
}
static int overlay_double_tap(''')
rep('    if(panel_tab==0&&rewind_mem)tile(16,365,608,58,"Hold to rewind",rewind_held);', '''    if(panel_tab==0){
        tile(16,365,298,58,rewind_enabled?"Rewind: On":"Rewind: Off",rewind_enabled);
        if(rewind_mem)tile(326,365,298,58,"Hold to rewind",rewind_held);
    }''')
rep('    if(panel_tab==0&&rewind_mem&&x>=16&&x<624&&y>=365&&y<423){rewind_held=1;panel_dirty=1;return;}', '''    if(panel_tab==0&&y>=365&&y<423){
        if(x>=16&&x<314){
            if(!configure_rewind(c,!rewind_enabled))status("Rewind unavailable");
            else status(!prefs_save(PREF_REWIND)?"Rewind changed - not saved":rewind_enabled?"Rewind on for this game":"Rewind off for this game");
            panel_dirty=1;return;
        }
        if(x>=326&&x<624&&rewind_mem){rewind_held=1;panel_dirty=1;return;}
    }''')
rep('    unsigned rewind_tick=0;\n    rewind_stride=c->stateSize(c);\n    if(second&&rewind_stride>0&&rewind_stride<=1024*1024)rewind_mem=malloc(rewind_stride*REWIND_STATES);',
    '    if(rewind_enabled&&second&&!configure_rewind(c,1)){rewind_enabled=0;status("Rewind unavailable");}\n'
    '    if(!second)rewind_enabled=0;')
a=s.index('double a=now();int advance=!rewind_held;')
b=s.index('        if(advance){',a)
s=s[:a]+'double a=now();int advance=rewind_mem?rewind_step(c):1;\n'+s[b:]
rep('    free(state);', '''    free(state);
    rewind_ok &= !rewind_enabled&&!rewind_mem&&rewind_step(c)&&!rewind_count&&!rewind_tick;
    if(configure_rewind(c,1)){
        c->busWrite16(c,0x03000000,0x5678);
        rewind_ok &= rewind_step(c)&&rewind_count==1;
        c->busWrite16(c,0x03000000,0xdead);
        rewind_held=1;
        rewind_ok &= rewind_step(c)&&c->busRead16(c,0x03000000)==0x5678&&rewind_count==0;
    }else rewind_ok=false;
    rewind_ok &= configure_rewind(c,0)&&!rewind_mem&&!rewind_enabled&&!rewind_count&&!rewind_tick&&!rewind_held;
    rewind_ok &= rewind_step(c)&&!rewind_tick;
    fprintf(stderr,"GBA rewind off, capture, playback and cache release: %s\\n",rewind_ok?"PASS":"FAIL");''')
p.write_text(s)
launcher=Path(sys.argv[1])/'tools/run-t2mgba'
l=launcher.read_text()
a=l.index('# Existing custom files always win')
b=l.index('# Seed files are read-only',a)
l=l[:a]+"""# Per-ROM identity profiles survive a filename/ZIP rename, and do not cross revisions.
# Explicit legacy pins remain valid and do not migrate or delete anyone's files.
unset T2MGBA_CHEAT_ID_DIR T2MGBA_CHEAT_FILE
if [ -n "$pinned_cheats" ]; then
    T2MGBA_CHEAT_FILE="/data/banana/gba-cheat-profiles/$cheat_name.cht"
    export T2MGBA_CHEAT_FILE
else
    T2MGBA_CHEAT_ID_DIR=/data/banana/gba-cheat-profiles
    export T2MGBA_CHEAT_ID_DIR
fi
"""+l[b:]
l=l.replace('"$T2MGBA_CHEAT_FILE" "$profile"','"${T2MGBA_CHEAT_FILE:-${T2MGBA_CHEAT_ID_DIR:-}}" "$profile"')
launcher.write_text(l)
