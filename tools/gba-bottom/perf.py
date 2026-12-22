"""Apply the low-overhead, latest-frame-only reflection path after integrate.py."""
import sys
from pathlib import Path
p=Path(sys.argv[1])/'tools/t2mgba.c'
s=p.read_text()
def rep(a,b):
    global s
    assert s.count(a)==1,(a,s.count(a))
    s=s.replace(a,b,1)

rep('static GLuint scanout_program,scanout_vao,control_program,control_vao,control_fbo,control_tex;',
    'static GLuint scanout_program,scanout_vao,control_fbo,control_tex;\nstatic void control_draw(void);\nstatic void water_publish(void);')
# Present top frame unchanged; take a low-resolution GPU sample before the swap.
rep('    SDL_GL_SwapWindow(w);\n}\n\n/* Exact revision', '    if(!mirror)water_publish();\n    SDL_GL_SwapWindow(w);\n}\n\n/* Exact revision')
anchor='static void toggle_control_menu(void){'
worker=r'''
/* The game owns the top display and never waits for a bottom fence or swap.
 * Each slot has its own immutable snapshot and cached full-resolution HUD.
 * Only the bottom worker consumes READY slots; it releases one only after
 * its GPU fence has completed. Latest-frame wins, never a fixed FPS cap. */
enum { WATER_FREE, WATER_WRITING, WATER_READY, WATER_READING };
enum { WATER_SLOTS=3, WATER_W=160, WATER_H=120 };
struct water_slot {
    SDL_atomic_t state;
    GLuint frame,hud;
    GLsync ready;
    unsigned serial,hud_generation;
    int overlay;
    float ripple[3];
};
static struct water_slot water_slots[WATER_SLOTS];
static SDL_Window* water_window;
static SDL_GLContext water_context;
static SDL_Thread* water_thread;
static SDL_sem* water_signal;
static SDL_atomic_t water_stop,water_running,water_failed;
static GLuint water_fbo;
static unsigned water_serial,water_hud_generation=1;
static unsigned water_dropped,water_published;
static const char* water_fast_vs="#version 300 es\nvoid main(){vec2 p=vec2(float((gl_VertexID<<1)&2),float(gl_VertexID&2));gl_Position=vec4(p*2.-1.,0,1);}\n";
static const char* water_fast_fs="#version 300 es\nprecision mediump float;precision highp int;uniform sampler2D frame,hud;uniform int overlay;uniform vec3 ripple;out vec4 color;void main(){vec2 uv=gl_FragCoord.xy/vec2(640.,480.);vec2 p=vec2(uv.x,1.-uv.y);if(ripple.z>=0.&&ripple.z<.75){vec2 d=uv-ripple.xy;float r=length(d);float a=r-ripple.z*.50;p.x+=sin(a*60.)*max(0.,1.-abs(a)*24.)*(.75-ripple.z)*.012;}vec3 c=texture(frame,clamp(p,vec2(0.),vec2(1.))).rgb;float depth=smoothstep(0.,.92,uv.y);c*=depth*vec3(.84,.92,.98);if(overlay!=0){vec4 o=texelFetch(hud,ivec2(gl_FragCoord.xy),0);if(o.a>.99){float ph=gl_FragCoord.x*.014;o.rgb=.70+.30*cos(ph+vec3(0.,2.0944,4.1888));}c=mix(c,o.rgb,o.a);}color=vec4(c,1.);}\n";
static void water_texture(GLuint* tex,int width,int height,GLint filter){
    glGenTextures(1,tex);glBindTexture(GL_TEXTURE_2D,*tex);
    glTexStorage2D(GL_TEXTURE_2D,1,GL_RGBA8,width,height);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,filter);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,filter);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
}
static int water_worker(void* unused){
    (void)unused;
    if(SDL_GL_MakeCurrent(water_window,water_context)){
        fprintf(stderr,"GBA bottom context could not move to worker: %s\n",SDL_GetError());SDL_AtomicSet(&water_failed,1);return 1;
    }
    SDL_GL_SetSwapInterval(0);
    SDL_SetThreadPriority(SDL_THREAD_PRIORITY_LOW);
    GLuint v=shader(GL_VERTEX_SHADER,water_fast_vs),f=shader(GL_FRAGMENT_SHADER,water_fast_fs),program=0,vao=0;
    if(v&&f){program=glCreateProgram();glAttachShader(program,v);glAttachShader(program,f);glLinkProgram(program);}
    if(v)glDeleteShader(v);if(f)glDeleteShader(f);
    GLint linked=0;if(program)glGetProgramiv(program,GL_LINK_STATUS,&linked);
    if(!linked){if(program)glDeleteProgram(program);SDL_GL_MakeCurrent(water_window,NULL);SDL_AtomicSet(&water_failed,1);return 1;}
    glGenVertexArrays(1,&vao);glBindVertexArray(vao);glUseProgram(program);
    glUniform1i(glGetUniformLocation(program,"frame"),0);glUniform1i(glGetUniformLocation(program,"hud"),1);
    const GLint u_overlay=glGetUniformLocation(program,"overlay"),u_ripple=glGetUniformLocation(program,"ripple");
    glViewport(0,0,640,480);glDisable(GL_BLEND);glDisable(GL_SCISSOR_TEST);glDisable(GL_DEPTH_TEST);
    SDL_AtomicSet(&water_running,1);
    unsigned shown=0;
    while(!SDL_AtomicGet(&water_stop)){
        int best=-1;
        for(int i=0;i<WATER_SLOTS;i++)
            if(SDL_AtomicGet(&water_slots[i].state)==WATER_READY &&
               (best<0||water_slots[i].serial>water_slots[best].serial))best=i;
        if(best<0){SDL_SemWaitTimeout(water_signal,8);continue;}
        SDL_SemTryWait(water_signal);
        struct water_slot* slot=&water_slots[best];
        if(!SDL_AtomicCAS(&slot->state,WATER_READY,WATER_READING))continue;
        /* Drop only unconsumed older snapshots, never a displayed one. The
         * producer's same-context writes remain ordered even if its fence is deleted. */
        for(int i=0;i<WATER_SLOTS;i++)if(i!=best&&SDL_AtomicGet(&water_slots[i].state)==WATER_READY&&water_slots[i].serial<slot->serial
            &&SDL_AtomicCAS(&water_slots[i].state,WATER_READY,WATER_READING)){
            if(water_slots[i].ready)glDeleteSync(water_slots[i].ready);
            water_slots[i].ready=NULL;SDL_AtomicSet(&water_slots[i].state,WATER_FREE);
        }
        GLenum ready;do{
            ready=glClientWaitSync(slot->ready,0,0);
            if(ready==GL_TIMEOUT_EXPIRED)SDL_Delay(1);
        }while(ready==GL_TIMEOUT_EXPIRED&&!SDL_AtomicGet(&water_stop));
        glDeleteSync(slot->ready);slot->ready=NULL;
        if(ready==GL_WAIT_FAILED){SDL_AtomicSet(&water_stop,1);SDL_AtomicSet(&slot->state,WATER_FREE);break;}
        if(SDL_AtomicGet(&water_stop)){SDL_AtomicSet(&slot->state,WATER_FREE);break;}
        glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,slot->frame);
        glActiveTexture(GL_TEXTURE1);glBindTexture(GL_TEXTURE_2D,slot->hud);
        glUniform1i(u_overlay,slot->overlay);glUniform3fv(u_ripple,1,slot->ripple);
        glDrawArrays(GL_TRIANGLES,0,3);
        GLsync done=glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE,0);glFlush();
        SDL_GL_SwapWindow(water_window);
        if(done){GLenum finished;do{
            finished=glClientWaitSync(done,0,0);if(finished==GL_TIMEOUT_EXPIRED)SDL_Delay(1);
        }while(finished==GL_TIMEOUT_EXPIRED&&!SDL_AtomicGet(&water_stop));
        if(finished==GL_WAIT_FAILED||finished==GL_TIMEOUT_EXPIRED){glFinish();SDL_AtomicSet(&water_stop,1);}
        glDeleteSync(done);}else{glFinish();SDL_AtomicSet(&water_stop,1);}
        SDL_AtomicSet(&slot->state,WATER_FREE);shown++;
    }
    SDL_AtomicSet(&water_running,0);
    glFinish();glDeleteVertexArrays(1,&vao);glDeleteProgram(program);
    SDL_GL_MakeCurrent(water_window,NULL);
    fprintf(stderr,"GBA bottom worker presented %u frames\n",shown);SDL_AtomicSet(&water_failed,1);return 0;
}
static int water_start(SDL_Window* w,SDL_GLContext ctx){
    water_window=w;water_context=ctx;
    water_signal=SDL_CreateSemaphore(0);if(!water_signal)return 0;
    glGenFramebuffers(1,&water_fbo);glGenFramebuffers(1,&control_fbo);
    for(unsigned i=0;i<WATER_SLOTS;i++){
        struct water_slot* slot=&water_slots[i];
        water_texture(&slot->frame,WATER_W,WATER_H,GL_LINEAR);
        water_texture(&slot->hud,640,480,GL_NEAREST);
        glBindFramebuffer(GL_FRAMEBUFFER,water_fbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,slot->frame,0);
        if(glCheckFramebufferStatus(GL_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE)goto fail;
        glBindFramebuffer(GL_FRAMEBUFFER,control_fbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,slot->hud,0);
        if(glCheckFramebufferStatus(GL_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE)goto fail;
    }
    glBindFramebuffer(GL_FRAMEBUFFER,0);glFlush();
    water_thread=SDL_CreateThread(water_worker,"GBA water",NULL);return water_thread!=NULL;
fail:glBindFramebuffer(GL_FRAMEBUFFER,0);return 0;
}
static void water_publish(void){
    if(!SDL_AtomicGet(&water_running))return;
    struct water_slot* slot=NULL;
    for(unsigned i=0;i<WATER_SLOTS;i++)if(SDL_AtomicCAS(&water_slots[i].state,WATER_FREE,WATER_WRITING)){slot=&water_slots[i];break;}
    if(!slot){water_dropped++;return;}
    /* The main game never reads the bottom image back or waits for it. */
    glBindFramebuffer(GL_READ_FRAMEBUFFER,0);glBindFramebuffer(GL_DRAW_FRAMEBUFFER,water_fbo);
    glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,slot->frame,0);
    glBlitFramebuffer(0,0,640,480,0,0,WATER_W,WATER_H,GL_COLOR_BUFFER_BIT,GL_LINEAR);
    glBindFramebuffer(GL_FRAMEBUFFER,0);
    slot->overlay=control_menu_open;
    if(slot->overlay){
        if(panel_dirty){++water_hud_generation;panel_dirty=0;}
        if(slot->hud_generation!=water_hud_generation){
            glBindFramebuffer(GL_FRAMEBUFFER,control_fbo);
            glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,slot->hud,0);
            control_draw();slot->hud_generation=water_hud_generation;
        }
    }
    glBindFramebuffer(GL_FRAMEBUFFER,0);glViewport(0,0,640,480);
    slot->ripple[2]=-1.f;
    if(wave_next){
        const unsigned i=(wave_next-1)%4;const double age=now()-waves[i].t;
        if(age>=0&&age<.75){slot->ripple[0]=waves[i].x/640.f;slot->ripple[1]=waves[i].y/480.f;slot->ripple[2]=(float)age;}
    }
    slot->ready=glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE,0);
    if(!slot->ready){SDL_AtomicSet(&water_running,0);SDL_AtomicSet(&water_stop,1);SDL_AtomicSet(&slot->state,WATER_FREE);return;}
    glFlush();slot->serial=++water_serial;water_published++;
    SDL_AtomicSet(&slot->state,WATER_READY);SDL_SemPost(water_signal);
}
static void water_fallback(SDL_Window* bottom,SDL_GLContext bottom_ctx,SDL_Window* top,SDL_GLContext top_ctx){
    if(!SDL_AtomicGet(&water_failed)||!bottom||!bottom_ctx||!panel_dirty)return;
    if(water_thread){SDL_WaitThread(water_thread,NULL);water_thread=NULL;}
    if(SDL_GL_MakeCurrent(bottom,bottom_ctx))return;
    GLuint saved=control_fbo;control_fbo=0;
    if(control_menu_open)control_draw();else{glBindFramebuffer(GL_FRAMEBUFFER,0);glDisable(GL_SCISSOR_TEST);glClearColor(0,0,0,1);glClear(GL_COLOR_BUFFER_BIT);panel_dirty=0;}
    control_fbo=saved;SDL_GL_SwapWindow(bottom);if(SDL_GL_MakeCurrent(top,top_ctx))quit=1;
}
static void water_shutdown(void){
    SDL_AtomicSet(&water_stop,1);if(water_signal)SDL_SemPost(water_signal);
    if(water_thread){SDL_WaitThread(water_thread,NULL);water_thread=NULL;}
    for(unsigned i=0;i<WATER_SLOTS;i++){
        if(water_slots[i].ready)glDeleteSync(water_slots[i].ready);
        if(water_slots[i].frame)glDeleteTextures(1,&water_slots[i].frame);
        if(water_slots[i].hud)glDeleteTextures(1,&water_slots[i].hud);
    }
    if(water_fbo)glDeleteFramebuffers(1,&water_fbo);if(control_fbo)glDeleteFramebuffers(1,&control_fbo);
    if(water_signal){SDL_DestroySemaphore(water_signal);water_signal=NULL;}
    fprintf(stderr,"GBA bottom snapshot published=%u skipped_busy=%u\n",water_published,water_dropped);
}
'''
rep(anchor,worker+'\n'+anchor)
rep('GLuint tex=0,fbo=0;unsigned rate=0;GLsync bottom_done=NULL;','GLuint tex=0,fbo=0;unsigned rate=0;')
a=s.index('                if(scanout_init()){control_program=scanout_program;control_vao=scanout_vao;}')
b=s.index('\n            }',a)
s=s[:a]+s[b:]
rep('    if(!scanout_init())goto done;\n    SDL_AudioSpec', '    if(!scanout_init())goto done;\n    if(second_ctx&&!water_start(second,second_ctx)){SDL_AtomicSet(&water_failed,1);fprintf(stderr,"GBA water worker unavailable; gameplay is independent\\n");}\n    SDL_AudioSpec')
rep('        if(bottom_done){glWaitSync(bottom_done,0,GL_TIMEOUT_IGNORED);glDeleteSync(bottom_done);bottom_done=NULL;}\n','')
a=s.index('        if(second){\n            GLsync top_ready=')
b=s.index('        double z=now();',a)
s=s[:a]+'        water_fallback(second,second_ctx,w,ctx);\n'+s[b:]
a=s.index('    if(bottom_done&&ctx&&w&&!SDL_GL_MakeCurrent(w,ctx))')
b=s.index('    if(ctx&&w)SDL_GL_MakeCurrent(w,ctx);',a)
s=s[:a]+'''    if(ctx&&w&&!SDL_GL_MakeCurrent(w,ctx))water_shutdown();
    azTraceStop();core=NULL;free(rewind_mem);
'''+s[b:]
# Top never uses the retained synchronous branch in the previous shader.
# Existing host fixtures still check the pre-existing shader's sharp top path.
p.write_text(s)
