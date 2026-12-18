#pragma once
// SDL2 runtime ABI. Only stable SDL2 public functions and PODs are used.
// Resolve against the board's existing SDL2 (including Banana KMS routing).
#include <chrono>
#include <csignal>
#include <dlfcn.h>
#include <thread>
#include "rgds_font.hpp"
#include "audio_resampler.hpp"
namespace rgds {
using Clock=std::chrono::steady_clock;
using fresh64::linux_input::LinuxPads;
namespace pad=fresh64::linux_input;
struct Window;struct Renderer;struct Texture;
struct Rect{int x,y,w,h;};
struct AudioSpec{int freq;uint16_t format;uint8_t channels,silence;uint16_t samples,padding;uint32_t size;void(*callback)(void*,uint8_t*,int);void* userdata;};
class Sdl{
    void* lib=nullptr;
    template<class T> T sym(const char* name){auto p=dlsym(lib,name);if(!p)throw std::runtime_error(std::string("SDL2 missing ")+name);return reinterpret_cast<T>(p);}
public:
#define SDL_FN(ret,name,...) ret (*name)(__VA_ARGS__)=nullptr;
    SDL_FN(int,Init,uint32_t) SDL_FN(void,Quit) SDL_FN(const char*,GetError)
    SDL_FN(Window*,CreateWindow,const char*,int,int,int,int,uint32_t) SDL_FN(void,DestroyWindow,Window*)
    SDL_FN(Renderer*,CreateRenderer,Window*,int,uint32_t) SDL_FN(void,DestroyRenderer,Renderer*)
    SDL_FN(int,GetRendererOutputSize,Renderer*,int*,int*)
    SDL_FN(Texture*,CreateTexture,Renderer*,uint32_t,int,int,int) SDL_FN(void,DestroyTexture,Texture*)
    SDL_FN(int,UpdateTexture,Texture*,const Rect*,const void*,int)
    SDL_FN(int,RenderCopy,Renderer*,Texture*,const Rect*,const Rect*) SDL_FN(void,RenderPresent,Renderer*)
    SDL_FN(int,RenderReadPixels,Renderer*,const Rect*,uint32_t,void*,int)
    SDL_FN(int,SetHint,const char*,const char*) SDL_FN(int,PollEvent,void*)
    SDL_FN(const uint8_t*,GetKeyboardState,int*)
    SDL_FN(uint32_t,OpenAudioDevice,const char*,int,const AudioSpec*,AudioSpec*,int)
    SDL_FN(void,CloseAudioDevice,uint32_t) SDL_FN(void,PauseAudioDevice,uint32_t,int)
    SDL_FN(int,QueueAudio,uint32_t,const void*,uint32_t) SDL_FN(uint32_t,GetQueuedAudioSize,uint32_t)
    SDL_FN(int,InitSubSystem,uint32_t)
#undef SDL_FN
    Sdl(){
        lib=dlopen("libSDL2-2.0.so.0",RTLD_NOW|RTLD_LOCAL);
        if(!lib)throw std::runtime_error("Board SDL2 runtime is missing");
        try{
#define LOAD(n) n=sym<decltype(n)>("SDL_" #n);
          LOAD(Init) LOAD(Quit) LOAD(GetError) LOAD(CreateWindow) LOAD(DestroyWindow)
          LOAD(CreateRenderer) LOAD(DestroyRenderer) LOAD(GetRendererOutputSize)
          LOAD(CreateTexture) LOAD(DestroyTexture) LOAD(UpdateTexture) LOAD(RenderCopy)
          LOAD(RenderReadPixels) LOAD(RenderPresent) LOAD(SetHint) LOAD(PollEvent) LOAD(GetKeyboardState)
          LOAD(OpenAudioDevice) LOAD(CloseAudioDevice) LOAD(PauseAudioDevice)
          LOAD(QueueAudio) LOAD(GetQueuedAudioSize) LOAD(InitSubSystem)
#undef LOAD
        }catch(...){dlclose(lib);throw;}
    }
    ~Sdl(){if(lib)dlclose(lib);}
    Sdl(const Sdl&)=delete;Sdl& operator=(const Sdl&)=delete;
};
class Display {
    Sdl& s;Window* window=nullptr;Renderer* renderer=nullptr;Texture* texture=nullptr;
    Texture* progressive=nullptr;
    Texture* hud=nullptr;
    static constexpr uint32_t rgb24=0x17101803u;
    bool init=false;
    void close(){
        if(hud)s.DestroyTexture(hud);
        if(progressive)s.DestroyTexture(progressive);
        if(texture)s.DestroyTexture(texture);
        if(renderer)s.DestroyRenderer(renderer);
        if(window)s.DestroyWindow(window);
        if(init)s.Quit();
    }
    void check(bool ok,const char* context){if(!ok)throw std::runtime_error(std::string(context)+": "+s.GetError());}
public:
    explicit Display(Sdl& api):s(api){
        try{
            check(s.Init(0x20u)==0,"SDL video");init=true;
            const bool nearest=s.SetHint("SDL_RENDER_SCALE_QUALITY","0")!=0;
            const char* driver=std::getenv("SDL_VIDEODRIVER");
            const bool dummy=driver&&std::string(driver)=="dummy";
            if(driver&&!std::strcmp(driver,"kmsdrm"))s.SetHint("SDL_RENDER_DRIVER","opengles2");
            window=s.CreateWindow("Michael64 experimental",0x2fff0000,0x2fff0000,640,480,dummy?0u:1u);
            check(window!=nullptr,"640x480 KMS window");
            renderer=s.CreateRenderer(window,-1,2);
            const bool accelerated=renderer!=nullptr;
            if(!renderer)renderer=s.CreateRenderer(window,-1,1);
            check(renderer!=nullptr,"SDL renderer");
            int w=0,h=0;check(s.GetRendererOutputSize(renderer,&w,&h)==0,"SDL display mode");
            if(w!=640||h!=480)throw std::runtime_error("Top LCD is not exactly 640x480; refuse to scale");
            // SDL_PIXELFORMAT_RGB24 (array RGB, 24 bits, 3 bytes).
            texture=s.CreateTexture(renderer,rgb24,1,640,480);
            check(texture!=nullptr,"RGB24 streaming texture");
            if(nearest)progressive=s.CreateTexture(renderer,rgb24,1,320,240);
            hud=s.CreateTexture(renderer,rgb24,1,176,20);
            std::cerr<<"SDL renderer="<<(accelerated?"accelerated":"software")
                     <<" 240p upload="<<(progressive?"320x240":"640x480")
                     <<" HUD="<<(hud?"separate":"composited")<<'\n';
        }catch(...){close();throw;}
    }
    ~Display(){close();}
    void show(const Bytes& rgb){
        if(rgb.size()!=640u*480u*3u)throw std::runtime_error("Invalid LCD frame length");
        check(s.UpdateTexture(texture,nullptr,rgb.data(),640*3)==0,"LCD texture");
        check(s.RenderCopy(renderer,texture,nullptr,nullptr)==0,"LCD copy");s.RenderPresent(renderer);
    }
    // Scale only a complete 320x240 scene, never the guest's cropped VI
    // window. Draw the HUD in output coordinates. Full 480i stays 1:1.
    void showGame(const fresh64::presentation::Latch& latch,const Bytes* strip=nullptr,bool verify=false){
        if(!latch.source()||(strip&&strip->size()!=640*20*3))throw std::runtime_error("Invalid game display data");
        const Rect dst{4,4,176,20};
        const bool small=progressive&&latch.sourceWidth()==320;
        if(strip&&!hud){
            Bytes composited=*latch.current();
            for(int y=0;y<dst.h;++y)std::copy_n(strip->data()+y*640*3,dst.w*3,
                composited.data()+((y+dst.y)*640+dst.x)*3);
            show(composited);return;
        }
        auto* target=small?progressive:texture;
        const auto& pixels=small?*latch.source():*latch.current();
        check(s.UpdateTexture(target,nullptr,pixels.data(),small?960:1920)==0,"Game upload");
        check(s.RenderCopy(renderer,target,nullptr,nullptr)==0,"Game presentation");
        if(strip){
            check(s.UpdateTexture(hud,nullptr,strip->data(),640*3)==0,"HUD upload");
            check(s.RenderCopy(renderer,hud,nullptr,&dst)==0,"HUD presentation");
        }
        // Only the test fixture pays for readback.
        if(verify){
            auto expected=*latch.current();
            if(strip)for(int y=0;y<dst.h;++y)std::copy_n(strip->data()+y*640*3,dst.w*3,
                expected.data()+((y+dst.y)*640+dst.x)*3);
            Bytes actual(expected.size());
            check(s.RenderReadPixels(renderer,nullptr,rgb24,actual.data(),640*3)==0,"Display readback");
            if(actual!=expected)throw std::runtime_error("Display pixels differ from LCD reference");
        }
        s.RenderPresent(renderer);
    }
    bool quit(){
        // SDL_Event is 56 bytes on supported SDL2 ABIs; aligned oversized buffer.
        alignas(8) std::array<uint32_t,16> e{};
        while(s.PollEvent(e.data()))if(e[0]==0x100u)return true;
        const auto* keys=s.GetKeyboardState(nullptr);return keys&&keys[41];
    }
    bool key(int scancode){int n=0;const auto* keys=s.GetKeyboardState(&n);return keys&&scancode<n&&keys[scancode];}
};
static void fillRect(Bytes& b,int x,int y,int w,int h,Byte r,Byte g,Byte bl){
    for(int yy=std::max(0,y);yy<std::min(480,y+h);++yy)for(int xx=std::max(0,x);xx<std::min(640,x+w);++xx){
        auto k=3u*(640u*unsigned(yy)+unsigned(xx));b[k]=r;b[k+1]=g;b[k+2]=bl;
    }
}
static void text(Bytes& b,int x,int y,const std::string& t,int scale=2,Byte r=232,Byte g=240,Byte bl=248){
    for(unsigned char ch:t){
        if(ch>=128)ch='?';
        for(int yy=0;yy<8;++yy)for(int xx=0;xx<8;++xx){
            if(font8x8_basic[ch][yy]&(1<<xx))fillRect(b,x+xx*scale,y+yy*scale,scale,scale,r,g,bl);
        }
        x+=8*scale;
    }
}
static Bytes card(const std::string& heading,const std::string& line,const std::string& extra=""){
    Bytes b(640u*480u*3u);fillRect(b,0,0,640,480,12,24,38);
    text(b,24,32,"MICHAEL64",3);text(b,24,80,heading);text(b,24,150,line);
    if(!extra.empty())text(b,24,182,extra);
    text(b,24,430,"Menu or R3: pause   L+R+Start: quit",2);return b;
}
static volatile std::sig_atomic_t interrupted=0;
static void stop(int){interrupted=1;}
static void signals(){std::signal(SIGINT,stop);std::signal(SIGTERM,stop);std::signal(SIGHUP,stop);}
static int choose(){
    Sdl s;Display d(s);LinuxPads pads("/dev/input",true);int selection=0;bool first=true;uint16_t prev=0;
    const std::array<std::string,3> labels={"Existing Michael64 (Mupen64Plus)","Michael64 experimental - 64DD IPL","Michael64 experimental - cart test"};
    auto draw=[&](){auto b=card("Choose emulator","D-pad: select   A: launch   B: cancel");
        for(int i=0;i<3;++i){if(i==selection)fillRect(b,16,208+i*58,608,48,37,88,130);text(b,28,224+i*58,labels[unsigned(i)],2);}
        d.show(b);};
    draw();
    while(!interrupted&&!d.quit()){
        pads.poll();const auto snapshot=pads.snapshot()[0];uint16_t buttons=snapshot.buttons;
        if(d.key(82))buttons|=pad::Up;
        if(d.key(81))buttons|=pad::Down;
        if(d.key(40))buttons|=pad::A;
        if(d.key(42))buttons|=pad::B;
        if(first){prev=buttons;first=false;}
        const uint16_t pressed=buttons&~prev;prev=buttons;
        if(pressed&pad::Up){selection=(selection+2)%3;draw();}
        if(pressed&pad::Down){selection=(selection+1)%3;draw();}
        if(pressed&pad::B)return 13;
        if(pressed&(pad::A|pad::Start))return 10+selection;
        std::this_thread::sleep_for(std::chrono::milliseconds(12));
    }
    return 13;
}
class Audio{
    Sdl& s;uint32_t dev=0;std::vector<int16_t> samples;
    michael64::AudioResampler resampler;
    bool started=false;
public:
    explicit Audio(Sdl& api):s(api){
        if(s.InitSubSystem(0x10u)!=0){std::cerr<<"Audio unavailable: "<<s.GetError()<<'\n';return;}
        AudioSpec wanted{};wanted.freq=44100;wanted.format=0x8010;wanted.channels=2;wanted.samples=1024;
        dev=s.OpenAudioDevice(nullptr,0,&wanted,nullptr,0);
        if(dev){samples.reserve(4096);}
        else std::cerr<<"Audio unavailable: "<<s.GetError()<<'\n';
    }
    ~Audio(){if(dev)s.CloseAudioDevice(dev);}
    void pause(bool on){if(dev&&started)s.PauseAudioDevice(dev,on?1:0);}
    void sample(michael64::AiPcmFrame frame,uint32_t sourceClock,uint32_t period){
        if(!dev||!period||sourceClock/period<1000||sourceClock/period>200000)return;
        resampler.push(frame,sourceClock,period,[&](michael64::AiPcmFrame f){
            samples.push_back(f.left);samples.push_back(f.right);
        });
        if(samples.size()>=2048){
            if(s.QueueAudio(dev,samples.data(),unsigned(samples.size()*2))!=0)
                throw std::runtime_error(std::string("Audio queue: ")+s.GetError());
            samples.clear();
            if(!started&&s.GetQueuedAudioSize(dev)>=44100u*4u/20u){
                started=true;s.PauseAudioDevice(dev,0);
            }
        }
    }
    void pace(){
        // Never discard valid PCM to hide an overfilled queue. Bound latency
        // using backpressure outside the CPU/AI timing path.
        while(dev&&started&&s.GetQueuedAudioSize(dev)>44100u*4u/8u&&!interrupted)
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
};
struct PauseMenu {
    enum Action {Wait,Redraw,Resume,Quit};
    uint16_t prior;
    bool exitSelected=false;
    explicit PauseMenu(uint16_t held):prior(held){}
    Action input(uint16_t buttons,bool menu){
        const auto pressed=buttons&~prior;prior=buttons;
        if(menu||(pressed&pad::B))return Resume;
        if(pressed&(pad::Up|pad::Down)){exitSelected=!exitSelected;return Redraw;}
        if(pressed&(pad::A|pad::Start))return exitSelected?Quit:Resume;
        return Wait;
    }
    Bytes draw(const std::string& fps,const std::string& driver,const std::string& status,const std::string& timing="")const{
        Bytes b(640*480*3);
        fillRect(b,0,0,640,480,12,24,38);
        text(b,32,32,"MICHAEL64",3);text(b,494,38,"PAUSED",2,98,222,207);
        fillRect(b,32,82,576,2,60,92,112);
        text(b,32,104,fps,2);
        text(b,32,137,driver.substr(0,36),2,171,200,214);
        text(b,32,165,status.substr(0,36),2,171,200,214);
        text(b,32,192,timing.substr(0,36),2,98,222,207);
        for(int i=0;i<2;++i){
            const int y=217+i*70;
            if(i==int(exitSelected))fillRect(b,24,y,592,58,26,100,134);
            text(b,48,y+21,i?"Quit to library":"Resume game");
        }
        text(b,32,370,"Use the game's save before quitting.",2,171,200,214);
        text(b,32,436,"D-pad: move   A: choose   B: resume");
        return b;
    }
};
static bool pauseGame(Display& d,Audio& audio,LinuxPads& pads,const std::string& fps,
                      const std::string& driver,const std::string& status,const std::string& timing){
    audio.pause(true);
    for(unsigned i=0;i<4;++i)pads.set_rumble(i,false);
    PauseMenu menu(pads.snapshot()[0].buttons);
    auto draw=[&]{d.show(menu.draw(fps,driver,status,timing));};
    draw();
    while(!interrupted&&!d.quit()){
        pads.poll();
        switch(menu.input(pads.snapshot()[0].buttons,pads.takeMenu())){
            case PauseMenu::Wait:break;
            case PauseMenu::Redraw:draw();break;
            case PauseMenu::Resume:pads.endMenu();audio.pause(false);return true;
            case PauseMenu::Quit:return false;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(8));
    }
    return false;
}
// Pause at the launcher entry, before its guest store requests the cartridge.
struct LauncherStart {
    enum Result { Wait, Start, Cancel };
    uint16_t previous;
    explicit LauncherStart(uint16_t held):previous(held){}
    Result input(uint16_t buttons){
        const uint16_t pressed=buttons&~previous;
        previous=buttons;
        if((buttons&(pad::L|pad::R|pad::Start))==(pad::L|pad::R|pad::Start)||(pressed&pad::B))return Cancel;
        return pressed&pad::Start?Start:Wait;
    }
};
static bool waitForLauncherStart(Display& d,LinuxPads& pads){
    pads.poll();
    LauncherStart gate(pads.snapshot()[0].buttons);
    d.show(card("Michael64 64DD", "Press START to launch", "B: return to library"));
    while(!interrupted&&!d.quit()){
        pads.poll();
        const auto selection=gate.input(pads.snapshot()[0].buttons);
        if(selection==LauncherStart::Start)return true;
        if(selection==LauncherStart::Cancel)return false;
        std::this_thread::sleep_for(std::chrono::milliseconds(8));
    }
    return false;
}
static int run(const char* rom,const char* ipl,const char* disk,const char* saves,bool fixture,uint64_t limit=0){
    Sdl s;Display d(s);Audio audio(s);Machine m;LinuxPads pads("/dev/input",true);
#ifdef FRESH64_COMPUTE
    fresh64::rdp::ComputeRdp gpu;
    if(gpu.start(std::getenv("MICHAEL64_RENDERER")?nullptr:"hardware"))m.compute=&gpu;
    auto prevMetrics=gpu.metrics();
#endif
    const auto message=fixture?"Isolated NDD handoff test":"Authentic 64DD IPL test";
    d.show(card(message,"Waiting for first complete frame","No gameplay or speed guarantee"));
    struct Context{Machine* machine;Audio* audio;} context{&m,&audio};
    m.audioContext=&context;m.audioSink=[](michael64::AiPcmFrame f,void* p){
        auto& c=*static_cast<Context*>(p);c.audio->sample(f,michael64::NativeAi::clockHz(c.machine->audioRegion),c.machine->ai.samplePeriodTicks());
    };
    m.linuxInput=&pads;
    bool storageAttached=false;
    try{
        m.startDd(fileBytes(rom),fileBytes(ipl),fileBytes(disk));
        if(fixture)m.stageLauncherFixture();
        m.pollLinuxInput();
        uint64_t shown=0;auto start=Clock::now(),last=start;uint64_t prevFields=0,prevShown=0,prevSteps=0;
        [[maybe_unused]] uint64_t prevBatches=0;
        uint64_t prevRsp=0;
        auto nextInput=start;
        std::string fps="LCD 0.0 FPS",timing;Bytes overlay(640*20*3);
        const auto updateHud=[&]{
            fillRect(overlay,0,0,176,20,12,24,38);text(overlay,4,3,fps,1);
        };
        updateHud();
        bool launchConfirmed=false;
        while(!interrupted&&(!limit||m.guestSteps<limit)){
            if(d.quit())break;
            if(!launchConfirmed&&m.bootStage==fresh64::dd::Stage::Launcher){
                const auto opened=Clock::now();
                if(!waitForLauncherStart(d,pads))break;
                launchConfirmed=true;
                const auto elapsed=Clock::now()-opened;
                start+=elapsed;last+=elapsed;
                std::cerr<<"64DD launch confirmed at step "<<m.guestSteps<<'\n';
            }
            // Service system controls by host time, even when the game does
            // not read Joybus, skips an idle loop or is still in the IPL.
            const auto hostTime=Clock::now();
            if(hostTime>=nextInput){
                pads.poll();nextInput=hostTime+std::chrono::milliseconds(6);
            }
            auto snapshots=pads.snapshot();
            constexpr auto quitChord=pad::L|pad::R|pad::Start;
            if((snapshots[0].buttons&quitChord)==quitChord)break;
            if(pads.takeMenu()){
                std::string driver="CPU rasterizer",status="Software rendering";
#ifdef FRESH64_COMPUTE
                if(!gpu.driver().empty())driver=gpu.driver();
                status=gpu.active()?"OpenGL ES batches "+std::to_string(gpu.batches()):"CPU: "+gpu.reason();
#endif
                std::cerr<<"Pause menu opened at step "<<m.guestSteps<<" "<<driver<<" "<<status<<'\n';
                if(!pauseGame(d,audio,pads,fps,driver,status,timing)){
                    std::cerr<<"Quit to library at step "<<m.guestSteps<<'\n';break;
                }
                std::cerr<<"Resumed at step "<<m.guestSteps<<'\n';
                m.pollLinuxInput();pad::forwardRumble(m.joybus,pads);
                if(shown)d.showGame(m.lcdFrame,&overlay);
                else d.show(card(message,"Waiting for first complete frame",fps));
                const auto duration=Clock::now()-hostTime;
                start+=duration;last+=duration;
                continue;
            }
            for(unsigned i=0;i<8192&&(!limit||m.guestSteps<limit);++i){
                if(m.delaySlot&&m.next+4==m.pc){
                    const auto budget=limit?std::min<uint64_t>(8192-i,limit-m.guestSteps):8192-i;
                    const auto skipped=m.skipIdle(unsigned(budget));
                    if(skipped){i+=skipped-1;continue;}
                }
                m.stepScheduled();
                // The launcher may be entered inside this batch. Return to the
                // frontend before executing any of its cartridge-switch code.
                if(!launchConfirmed&&m.bootStage==fresh64::dd::Stage::Launcher)break;
                if(!storageAttached&&m.bootStage==fresh64::dd::Stage::CartridgeIpl3){
                    prevRsp=0; // The disk-to-cartridge handoff resets the RSP.
                    for(auto& p:m.joybus.paks)p.type=Joybus::Accessory::ControllerPak;
                    m.attachStorage(saves);storageAttached=true;
                }
                auto gen=m.lcdFrame.generation();
                if(gen!=shown){
                    shown=gen;
                    d.showGame(m.lcdFrame,&overlay);
                }
            }
            const auto now=Clock::now();const double secs=std::chrono::duration<double>(now-last).count();
            if(secs>=1){
                uint64_t batches=0;
                const char* backend="CPU";
#ifdef FRESH64_COMPUTE
                batches=gpu.batches();
                backend=gpu.label(prevBatches);
                const auto metrics=gpu.metrics();
                timing.clear();
                if(gpu.active()&&batches>prevBatches&&shown>prevShown){
                    std::ostringstream times;
                    times<<std::fixed<<std::setprecision(1)
                         <<"GL "<<(metrics.dispatchMs-prevMetrics.dispatchMs)/(shown-prevShown)
                         <<"  Resolve "<<(metrics.resolveMs-prevMetrics.resolveMs)/(shown-prevShown)<<" ms/frame";
                    timing=times.str();
                }
                prevMetrics=metrics;
#endif
                // Count successful RDP dispatches, not SDL texture uploads.
                std::ostringstream label;
                label<<std::fixed<<std::setprecision(1)<<"LCD "<<(shown-prevShown)/secs
                     <<" FPS "<<backend;
                fps=label.str();updateHud();
                std::cerr<<fps<<" VI "<<(m.viFields-prevFields)/secs<<" fields/s CPU "<<(m.guestSteps-prevSteps)/secs
                    <<" steps/s RSP "<<(uint32_t(m.rsp.instructions-prevRsp)/secs)
                    <<" inst/s GL batches "<<(batches-prevBatches)<<" stage "<<fresh64::dd::stageName(m.bootStage)<<" held "<<m.heldClearFrames
                    <<" black "<<m.heldBlackFrames<<" GS "<<m.gsPresses<<" "<<timing<<'\n';
                if(!shown)d.show(card(message,"Waiting for first complete frame",fps));
                prevBatches=batches;prevRsp=m.rsp.instructions;
                last=now;prevFields=m.viFields;prevShown=shown;prevSteps=m.guestSteps;
            }
            // At most nominal guest CPU speed; no frameskip.
            const auto target=start+std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(double(m.guestSteps)/93750000.0));
            if(target>now)std::this_thread::sleep_until(target);
            audio.pace();
        }
        m.retireRdp();
#ifdef FRESH64_COMPUTE
        if(m.compute)gpu.report();
#endif
        if(storageAttached){m.flushStorage();std::cerr<<"Game storage flushed\n";}
        std::cerr<<"Experimental session ended: steps="<<m.guestSteps<<" LCD candidates="<<m.expandedFrames
                 <<" stage="<<fresh64::dd::stageName(m.bootStage)<<'\n';
    }catch(const std::exception& e){
        std::cerr<<"Experimental session stopped: "<<e.what()<<'\n';
        d.show(card("Experimental session stopped","See n64-experimental.log","Returning to library"));
        std::this_thread::sleep_for(std::chrono::seconds(3));return 2;
    }
    return 0;
}
static int notice(){
    Sdl s;Display d(s);d.show(card("Experimental image missing or invalid",
        "Place 64DD_IPL.n64 or the supplied ZIP","in /data/bios; see launch log."));
    const auto until=Clock::now()+std::chrono::seconds(5);
    while(!interrupted&&Clock::now()<until&&!d.quit())std::this_thread::sleep_for(std::chrono::milliseconds(50));
    return 0;
}
static int smoke(){
    Sdl s;Display d(s);Audio a(s);auto b=card("Original display fixture","640x480 output");
    d.show(b);
    LauncherStart launcher(pad::Start);
    demand(launcher.input(pad::Start)==LauncherStart::Wait,"Held Start auto-launched");
    demand(launcher.input(0)==LauncherStart::Wait,"Start release auto-launched");
    demand(launcher.input(pad::A)==LauncherStart::Wait,"A auto-launched");
    demand(launcher.input(pad::Start)==LauncherStart::Start,"Fresh Start did not launch");
    demand(launcher.input(pad::B)==LauncherStart::Cancel,"B did not cancel");
    LauncherStart quit(0);
    demand(quit.input(pad::L|pad::R|pad::Start)==LauncherStart::Cancel,"Quit chord launched");
    std::cout<<"PASS: 64DD launcher requires a fresh Start press\n";
    PauseMenu menu(pad::A);
    demand(menu.input(pad::A,false)==PauseMenu::Wait,"Held A entered menu");
    demand(menu.input(pad::Down,false)==PauseMenu::Redraw,"Down must select quit");
    d.show(menu.draw("LCD 6.0 FPS CPU","Software renderer","No GPU dispatch"));
    demand(menu.input(pad::Down,false)==PauseMenu::Wait,"Held button repeated");
    demand(menu.input(pad::A,false)==PauseMenu::Quit,"Menu quit");
    demand(menu.input(pad::B,false)==PauseMenu::Resume&&menu.input(0,true)==PauseMenu::Resume,"Menu resume");
    PauseMenu initial(0);
    demand(initial.input(pad::A,false)==PauseMenu::Resume,"Default resume");
    std::cout<<"PASS: pause menu, held input, resume and quit selection\n";
#ifdef FRESH64_COMPUTE
    const char* mode=std::getenv("MICHAEL64_RENDERER");
    if(mode&&std::string(mode)=="gles"){
        fresh64::rdp::ComputeRdp gpu;
        demand(gpu.start("gles"),"Requested compute test needs ES 3.1");
        testExpandedMachine(&gpu);
        demand(gpu.active()&&gpu.batches(),"GLES integration test used CPU fallback");
        gpu.report();
    }
#endif
    fresh64::presentation::Latch fixture;
    Bytes strip(640*20*3,37);text(strip,4,3,"LCD 60.0 FPS",1);
    for(unsigned width:{320u,640u,320u}){
        Bytes rgb(width*(width*3/4)*3);
        for(size_t i=0;i<rgb.size();++i)rgb[i]=Byte(i*37+(i>>10));
        if(!fixture.submit(rgb,width,width*3/4,true))throw std::runtime_error("Display fixture rejected");
        d.showGame(fixture,nullptr,true);
        d.showGame(fixture,&strip,true);
    }
    for(int i=0;i<2048;++i)a.sample({0,0},44100,1);
    std::cout<<"PASS: SDL2 exact 640x480 upload and 44100 Hz audio adapter\n";return 0;
}
}
