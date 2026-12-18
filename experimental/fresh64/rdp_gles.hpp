#pragma once
#include <EGL/egl.h>
#include <GLES3/gl3.h>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>

// First RDP backend: RGBA5551 fill cycle. R/G store the two guest bytes;
// alpha is a write mask so untouched RDRAM bytes never get replaced.
class GlesRdp {
    static constexpr int Width=320, Height=240;
    EGLDisplay display=EGL_NO_DISPLAY;
    EGLContext context=EGL_NO_CONTEXT;
    EGLSurface surface=EGL_NO_SURFACE;
    GLuint texture=0, target=0, vao=0, program=0;
    GLint colors=-1;
    std::vector<uint8_t> pixels=std::vector<uint8_t>(Width*Height*4);
    unsigned left=Width, top=Height, right=0, bottom=0;
    uint32_t base=0;
    unsigned draws=0;
    static void require(bool ok,const char* what) {
        if(!ok)throw std::runtime_error(what);
    }
    static GLuint shader(GLenum type,const char* source) {
        GLuint id=glCreateShader(type);
        glShaderSource(id,1,&source,nullptr);
        glCompileShader(id);
        GLint ok=0;
        glGetShaderiv(id,GL_COMPILE_STATUS,&ok);
        if(!ok){
            char log[1024]={};
            glGetShaderInfoLog(id,sizeof log,nullptr,log);
            glDeleteShader(id);
            throw std::runtime_error(std::string("GLES shader: ")+log);
        }
        return id;
    }
    void close() noexcept {
        if(display==EGL_NO_DISPLAY)return;
        if(context!=EGL_NO_CONTEXT && eglGetCurrentContext()==context){
            glDeleteProgram(program);
            glDeleteVertexArrays(1,&vao);
            glDeleteFramebuffers(1,&target);
            glDeleteTextures(1,&texture);
            eglMakeCurrent(display,EGL_NO_SURFACE,EGL_NO_SURFACE,EGL_NO_CONTEXT);
        }
        if(surface!=EGL_NO_SURFACE)eglDestroySurface(display,surface);
        if(context!=EGL_NO_CONTEXT)eglDestroyContext(display,context);
        eglTerminate(display);
    }
    void setup(){
        display=eglGetDisplay(EGL_DEFAULT_DISPLAY);
        require(display!=EGL_NO_DISPLAY && eglInitialize(display,nullptr,nullptr),"Cannot initialize EGL");
        require(eglBindAPI(EGL_OPENGL_ES_API),"Cannot select EGL OpenGL ES API");
        const EGLint attrs[]={EGL_SURFACE_TYPE,EGL_PBUFFER_BIT,EGL_RENDERABLE_TYPE,EGL_OPENGL_ES3_BIT,EGL_NONE};
        EGLConfig config=nullptr;
        EGLint count=0;
        require(eglChooseConfig(display,attrs,&config,1,&count) && count==1,"No OpenGL ES 3 EGL config");
        const EGLint ctx[]={EGL_CONTEXT_CLIENT_VERSION,3,EGL_NONE};
        context=eglCreateContext(display,config,EGL_NO_CONTEXT,ctx);
        require(context!=EGL_NO_CONTEXT,"Cannot create OpenGL ES 3 context");
        const EGLint size[]={EGL_WIDTH,1,EGL_HEIGHT,1,EGL_NONE};
        surface=eglCreatePbufferSurface(display,config,size);
        require(surface!=EGL_NO_SURFACE && eglMakeCurrent(display,surface,surface,context),"Cannot create EGL pbuffer");
        glGenTextures(1,&texture);
        glBindTexture(GL_TEXTURE_2D,texture);
        glTexStorage2D(GL_TEXTURE_2D,1,GL_RGBA8,Width,Height);
        glGenFramebuffers(1,&target);
        glBindFramebuffer(GL_FRAMEBUFFER,target);
        glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,texture,0);
        require(glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE,"Incomplete GLES RDP target");
        static constexpr auto vs=R"(#version 300 es
void main() {
    gl_Position = vec4(gl_VertexID == 1 ? 3.0 : -1.0, gl_VertexID == 2 ? 3.0 : -1.0, 0.0, 1.0);
}
)";
        static constexpr auto fs=R"(#version 300 es
precision highp float;
precision highp int;
uniform ivec4 packedColors;
out vec4 pixel;
void main() {
    // Framebuffer row zero corresponds to guest row zero in this offscreen target.
    ivec2 bytes = (int(gl_FragCoord.x) & 1) == 0 ? packedColors.xy : packedColors.zw;
    pixel = vec4(vec2(bytes) / 255.0, 0.0, 1.0);
}
)";
        program=glCreateProgram();
        GLuint v=shader(GL_VERTEX_SHADER,vs);
        glAttachShader(program,v);
        glDeleteShader(v);
        GLuint f=shader(GL_FRAGMENT_SHADER,fs);
        glAttachShader(program,f);
        glDeleteShader(f);
        glLinkProgram(program);
        GLint linked=0;
        glGetProgramiv(program,GL_LINK_STATUS,&linked);
        require(linked,"Cannot link GLES RDP program");
        glUseProgram(program);
        colors=glGetUniformLocation(program,"packedColors");
        require(colors>=0,"Missing GLES fill uniform");
        glGenVertexArrays(1,&vao);
        glBindVertexArray(vao);
        glViewport(0,0,Width,Height);
        glDisable(GL_DITHER);
        glDisable(GL_BLEND);
        require(glGetError()==GL_NO_ERROR,"Cannot initialize GLES RDP target");
    }
public:
    GlesRdp(){try{setup();}catch(...){close();throw;}}
    ~GlesRdp(){close();}
    GlesRdp(const GlesRdp&)=delete;
    GlesRdp& operator=(const GlesRdp&)=delete;
    const char* renderer() const {
        return reinterpret_cast<const char*>(glGetString(GL_RENDERER));
    }
    unsigned drawCount() const {return draws;}
    void draw(uint32_t addr,unsigned l,unsigned t,unsigned r,unsigned b,uint32_t fill){
        if(!right){
            base=addr;
            glDisable(GL_SCISSOR_TEST);
            glClearColor(0,0,0,0);
            glClear(GL_COLOR_BUFFER_BIT);
            glEnable(GL_SCISSOR_TEST);
        }
        require(base==addr,"GLES RDP switched targets without flushing");
        glScissor(l,t,r-l,b-t);
        glUniform4i(colors,fill>>24,(fill>>16)&255,(fill>>8)&255,fill&255);
        glDrawArrays(GL_TRIANGLES,0,3);
        ++draws;
        if(l<left)left=l;
        if(t<top)top=t;
        if(r>right)right=r;
        if(b>bottom)bottom=b;
    }
    void flush(std::vector<uint8_t>& ram){
        if(!right)return;
        const unsigned w=right-left;
        glReadPixels(left,top,w,bottom-top,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
        require(glGetError()==GL_NO_ERROR,"GLES RDP draw or readback failed");
        for(unsigned y=top;y<bottom;++y)for(unsigned x=left;x<right;++x){
            const size_t p=4u*((y-top)*w+x-left);
            if(!pixels[p+3])continue;
            const size_t dst=base+2u*(y*Width+x);
            ram[dst]=pixels[p];
            ram[dst+1]=pixels[p+1];
        }
        left=Width;top=Height;right=bottom=0;
    }
};
