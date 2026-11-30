#pragma once
#include "azeezos_ai_cheats.h"
#include <random>
#include <stdexcept>
#include <spawn.h>
#include <sys/wait.h>
#include <cerrno>
#include <glob.h>
#include <fcntl.h>
#include <chrono>
#include <cstdint>
#include <vector>
extern char** environ;
namespace banana::azdev {
inline constexpr const char* base="https://api.github.com/repos/michaelodorisio137-blip/bananaosotg";
struct Result {
    std::mutex lock;
    bool done=false,ok=false,buildPassed=false,tracking=false;
    std::string id,message,url,conversation;
};
inline std::string newId(){
    std::random_device r;
    char b[33];snprintf(b,sizeof b,"%08x%08x%08x%08x",unsigned(r()),unsigned(r()),unsigned(r()),unsigned(r()));
    return b;
}
inline bool validId(const std::string& id){
    return id.size()==32&&id.find_first_not_of("0123456789abcdef")==std::string::npos;
}
inline std::string api(const std::string& path,const std::string& request,long& status){
    const char* key=getenv("AZEEZOS_GITHUB_TOKEN");
    if(!key||!*key||std::string(key).find_first_of("\r\n")!=std::string::npos)throw std::runtime_error("Configure scoped GitHub Actions token.");
    Curl c;if(!c.load())throw std::runtime_error("HTTPS unavailable");
    void* lib=dlopen("libcurl.so.4",RTLD_NOW|RTLD_LOCAL);
    if(!lib)throw std::runtime_error("HTTPS unavailable");
    auto append=reinterpret_cast<void*(*)(void*,const char*)>(dlsym(lib,"curl_slist_append"));
    auto freeList=reinterpret_cast<void(*)(void*)>(dlsym(lib,"curl_slist_free_all"));
    void* h=c.init();
    if(!append||!freeList||!h){if(h)c.cleanup(h);dlclose(lib);throw std::runtime_error("HTTPS initialization failed");}
    std::string auth="Authorization: Bearer "+std::string(key),url=std::string(base)+path,body;
    void* headers=nullptr;
    for(const char* line:{auth.c_str(),static_cast<const char*>("Accept: application/vnd.github+json"),static_cast<const char*>("Content-Type: application/json"),static_cast<const char*>("X-GitHub-Api-Version: 2022-11-28")}){
        void* p=append(headers,line);
        if(!p){if(headers)freeList(headers);c.cleanup(h);dlclose(lib);throw std::runtime_error("HTTPS header allocation failed");}
        headers=p;
    }
    c.setopt(h,10002,url.c_str());c.setopt(h,10023,headers);
    c.setopt(h,10018,"AzeezOS-RGDS");c.setopt(h,10001,&body);c.setopt(h,20011,aicheat::bounded);
    c.setopt(h,13,25L);c.setopt(h,78,10L);c.setopt(h,99,1L);c.setopt(h,64,1L);c.setopt(h,81,2L);
    if(!request.empty())c.setopt(h,10015,request.c_str());
    int rc=c.perform(h);c.getinfo(h,0x200002,&status);
    c.cleanup(h);freeList(headers);dlclose(lib);
    if(rc)throw std::runtime_error("GitHub connection failed");
    return body;
}
inline std::string tail(std::string s,size_t n){
    if(s.size()<=n)return s;
    size_t start=s.size()-n;
    while(start<s.size()&&(static_cast<unsigned char>(s[start])&0xc0)==0x80)++start;
    return s.substr(start);
}

inline std::string observation(){
    std::string out="Read-only live diagnostic snapshot (not an FPS measurement):\n";
    auto read=[&](const std::string& label,const std::string& path){
        std::ifstream f(path);char b[160]={};f.getline(b,sizeof b);
        if(f.gcount()>0 && out.size()<3800){
            std::string v(b);for(char& c:v)if(static_cast<unsigned char>(c)<32)c=' ';
            out+=label+": "+v+"\n";
        }
    };
    read("firmware","/etc/banana/version");read("load","/proc/loadavg");
    auto group=[&](const char* pattern,const std::vector<std::string>& fields){
        glob_t g={};if(glob(pattern,0,nullptr,&g)==0){
            for(size_t i=0;i<g.gl_pathc && i<16;i++){
                std::string p=g.gl_pathv[i],label=p.substr(p.find_last_of('/')+1);
                for(const auto& field:fields)read(label+"/"+field,p+"/"+field);
            }
        }globfree(&g);
    };
    group("/sys/devices/system/cpu/cpufreq/policy*",{"scaling_governor","scaling_cur_freq","scaling_max_freq"});
    group("/sys/class/devfreq/*",{"governor","cur_freq","max_freq"});
    group("/sys/class/thermal/thermal_zone*",{"type","temp"});
    std::ifstream m("/proc/meminfo");std::string l;
    while(std::getline(m,l))if(l.rfind("MemAvailable:",0)==0||l.rfind("MemTotal:",0)==0)out+=l+"\n";
    return out;
}
inline void png32(std::string& s,uint32_t n){for(int i=24;i>=0;i-=8)s+=char(n>>i);}
inline void pngchunk(std::string& png,const char* type,const std::string& data){
    png32(png,static_cast<uint32_t>(data.size()));std::string block=std::string(type,4)+data;png+=block;
    uint32_t crc=~uint32_t(0);for(unsigned char c:block){crc^=c;for(int i=0;i<8;i++)crc=(crc>>1)^(0xedb88320u & (0u-(crc&1u)));}png32(png,~crc);
}
inline std::string screenPng(const std::string& rgb){
    constexpr unsigned w=320,h=240;if(rgb.size()!=w*h*3)return {};
    std::string raw;for(unsigned y=0;y<h;y++){raw+='\0';raw.append(rgb,y*w*3,w*3);}
    std::string z;z+=char(0x78);z+=char(0x01);
    for(size_t p=0;p<raw.size();){unsigned n=static_cast<unsigned>(std::min<size_t>(65535,raw.size()-p));
        z+=char(p+n==raw.size()?1:0);z+=char(n);z+=char(n>>8);z+=char(~n);z+=char((~n)>>8);z.append(raw,p,n);p+=n;}
    uint32_t a=1,b=0;for(unsigned char c:raw){a=(a+c)%65521;b=(b+a)%65521;}png32(z,(b<<16)|a);
    std::string png="\x89PNG\r\n\x1a\n",ih;png32(ih,w);png32(ih,h);ih+=char(8);ih+=char(2);ih.append(3,'\0');
    pngchunk(png,"IHDR",ih);pngchunk(png,"IDAT",z);pngchunk(png,"IEND",{});return png;
}
inline std::string screen64(const std::string& s){
    const char* t="ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";std::string o;
    for(size_t i=0;i<s.size();i+=3){unsigned v=static_cast<unsigned char>(s[i])<<16;
        if(i+1<s.size())v|=static_cast<unsigned char>(s[i+1])<<8;
        if(i+2<s.size())v|=static_cast<unsigned char>(s[i+2]);
        o+=t[(v>>18)&63];o+=t[(v>>12)&63];o+=i+1<s.size()?t[(v>>6)&63]:'=';o+=i+2<s.size()?t[v&63]:'=';
    }return o;
}
inline std::string observeImage(){
    const char* req="/run/banana/az-observe-request",*frame="/run/banana/az-observe-frame";
    // One explicit capture; no background stream and no GPU readback.
    int fd=open(req,O_WRONLY|O_CREAT|O_EXCL|O_CLOEXEC,0600);if(fd<0)return {};
    close(fd);
    // Producer atomically publishes the frame then removes the request.
    std::string rgb;
    for(int i=0;i<20;i++){
        std::this_thread::sleep_for(std::chrono::milliseconds(75));
        if(access(req,F_OK)!=0){
            std::ifstream f(frame,std::ios::binary);rgb.resize(320*240*3);
            if(!f.read(&rgb[0],rgb.size())||f.peek()!=std::char_traits<char>::eof())rgb.clear();
            break;
        }
    }
    unlink(req);unlink(frame);return screen64(screenPng(rgb));
}

inline std::shared_ptr<Result> chat(std::string prompt,std::string history,bool observe=false,bool general=false){
    auto r=std::make_shared<Result>();
    std::thread([r,prompt,history,observe,general]{
        bool ok=false;std::string message,conversation;
        try{
            if(prompt.empty()||prompt.size()>800)throw std::runtime_error("Enter a message (1-800 characters).");
            const char* key=getenv("AZEEZOS_OPENAI_API_KEY");
            if(!key||!*key)key=getenv("OPENAI_API_KEY");
            if(!key||!*key||std::string(key).find_first_of("\r\n")!=std::string::npos)throw std::runtime_error("Configure the OpenAI API key in the service environment.");
            const char* model=getenv("AZEEZOS_AI_MODEL");
            Curl c;if(!c.load())throw std::runtime_error("HTTPS unavailable");
            void* lib=dlopen("libcurl.so.4",RTLD_NOW|RTLD_LOCAL);
            if(!lib)throw std::runtime_error("HTTPS unavailable");
            auto append=reinterpret_cast<void*(*)(void*,const char*)>(dlsym(lib,"curl_slist_append"));
            auto freeList=reinterpret_cast<void(*)(void*)>(dlsym(lib,"curl_slist_free_all"));
            void* h=c.init();
            if(!append||!freeList||!h){if(h)c.cleanup(h);dlclose(lib);throw std::runtime_error("HTTPS initialization failed");}
            std::string auth="Authorization: Bearer "+std::string(key),body;
            void* headers=append(nullptr,auth.c_str());
            void* next=headers?append(headers,"Content-Type: application/json"):nullptr;
            if(!next){if(headers)freeList(headers);c.cleanup(h);dlclose(lib);throw std::runtime_error("HTTPS header allocation failed");}
            headers=next;
            std::string input=(general?std::string("You are an AI assistant in AzeezOS. Answer the user directly and clearly. You have no device, shell, or account access unless explicitly provided. Keep replies readable on a 640x480 screen."):std::string("You are AzeezOS\'s handheld development assistant. Discuss firmware changes concisely. Do not claim a change was built or installed. The separate Build control sends a scoped proposal for compilation and protected review. Reply in at most 65 words."))+"\n\nRecent conversation:\n"+tail(history,6000)+"\nUser: "+prompt;
            std::string image;
            if(observe){input+="\n"+observation();image=observeImage();
                input+=image.empty()?"\nNo current producer screenshot available. Do not infer visuals.":"\nAttached: one 320x240 producer source frame; not necessarily final GPU scanout. Diagnose only visible evidence.";}
            std::string content=aicheat::quoted(input);
            if(!image.empty())content="[{\"role\":\"user\",\"content\":[{\"type\":\"input_text\",\"text\":"+aicheat::quoted(input)+"},{\"type\":\"input_image\",\"image_url\":"+aicheat::quoted("data:image/png;base64,"+image)+"}]}]";
            std::string req="{\"model\":"+aicheat::quoted(model&&*model?model:"gpt-5-mini")+",\"store\":false,\"max_output_tokens\":1200,\"input\":"+content+"}";
            c.setopt(h,10002,"https://api.openai.com/v1/responses");c.setopt(h,10023,headers);c.setopt(h,10015,req.c_str());
            c.setopt(h,10001,&body);c.setopt(h,20011,aicheat::bounded);
            c.setopt(h,13,90L);c.setopt(h,78,10L);c.setopt(h,99,1L);c.setopt(h,64,1L);c.setopt(h,81,2L);
            int rc=c.perform(h);long status=0;c.getinfo(h,0x200002,&status);c.cleanup(h);freeList(headers);dlclose(lib);
            if(rc||status!=200)throw std::runtime_error("AI chat failed (HTTP "+std::to_string(status)+")");
            message=aicheat::answer(body);if(message.empty())throw std::runtime_error("No completed AI reply");
            conversation=tail(history+"\nUser: "+prompt+"\nAssistant: "+message+"\n",6000);
            ok=true;
        }catch(const std::exception& e){message=e.what();}
        std::lock_guard<std::mutex> l(r->lock);r->ok=ok;r->message=message;r->conversation=conversation;r->done=true;
    }).detach();return r;
}
inline std::shared_ptr<Result> submit(std::string feature,std::string parent="",std::string context=""){
    auto r=std::make_shared<Result>();
    std::thread([r,feature,parent,context]{
        std::string id,message;bool ok=false;
        try{
            if(feature.empty()||feature.size()>800)throw std::runtime_error("Feature request must be 1-800 characters.");
            if(!parent.empty()&&!validId(parent))throw std::runtime_error("Invalid prior request");
            id=newId();long status=0;
            std::string payload="{\"ref\":\"azeezos-2.0\",\"inputs\":{\"feature_request\":"+aicheat::quoted(feature)+",\"request_id\":"+aicheat::quoted(id)+",\"parent_request_id\":"+aicheat::quoted(parent)+",\"conversation_context\":"+aicheat::quoted(tail(context,2000))+"}}";
            api("/actions/workflows/validate-custom.yml/dispatches",payload,status);
            if(status!=204&&status!=200)throw std::runtime_error("Request rejected (HTTP "+std::to_string(status)+"). Check token and workflow.");
            ok=true;message="Submitted. Tap Status for actual build progress.";
        }catch(const std::exception& e){message=e.what();}
        std::lock_guard<std::mutex> l(r->lock);r->id=ok?id:"";r->ok=ok;r->message=message;r->tracking=ok;r->done=true;
    }).detach();return r;
}
inline std::shared_ptr<Result> poll(std::string id){
    auto r=std::make_shared<Result>();
    std::thread([r,id]{
        std::string message,url;bool ok=false,passed=false,tracking=true;
        try{
            if(!validId(id))throw std::runtime_error("No active feature request");
            long status=0;
            auto body=api("/actions/workflows/validate-custom.yml/runs?branch=azeezos-2.0&event=workflow_dispatch&per_page=30","",status);
            if(status!=200)throw std::runtime_error("Status request failed (HTTP "+std::to_string(status)+")");
            auto j=parseJson(body);auto runs=j?j->get("workflow_runs"):nullptr;
            if(!runs||!runs->isArr())throw std::runtime_error("Invalid GitHub reply");
            message="Request accepted; waiting for GitHub to list it.";
            for(auto& w:runs->arr){
                if(!w||w->str("display_title")!="AzeezOS AI "+id)continue;
                auto st=w->str("status"),result=w->str("conclusion");
                url=w->str("html_url");
                if(url.rfind("https://github.com/michaelodorisio137-blip/bananaosotg/actions/runs/",0)!=0)url.clear();
                passed=st=="completed"&&result=="success";tracking=st!="completed";
                message=st=="completed"?(passed?"Build passed. Request review to install, or build another change.":"Build ended: "+result+"; last successful base kept."):"Building: "+st;
                break;
            }
            ok=true;
        }catch(const std::exception& e){
            tracking=validId(id);
            message=e.what();
            if(tracking)message+="; automatic status retry scheduled.";
        }
        // A temporary HTTPS/API failure must not stop tracking an accepted build.
        // Only a terminal workflow result or invalid request ID stops polling.
        std::lock_guard<std::mutex> l(r->lock);r->id=id;r->ok=ok;r->message=message;r->url=url;r->buildPassed=passed;r->tracking=tracking;r->done=true;
    }).detach();return r;
}
// Request protected review of the exact successful proposal. This does not
// grant approval; GitHub's release-review environment still requires a reviewer.
inline std::shared_ptr<Result> review(std::string id){
    auto r=std::make_shared<Result>();
    std::thread([r,id]{
        bool ok=false;std::string message,url;
        try{
            if(!validId(id))throw std::runtime_error("No active feature request");
            long status=0;
            auto body=api("/actions/workflows/validate-custom.yml/runs?branch=azeezos-2.0&event=workflow_dispatch&per_page=30","",status);
            if(status!=200)throw std::runtime_error("Review lookup failed (HTTP "+std::to_string(status)+")");
            auto j=parseJson(body);auto runs=j?j->get("workflow_runs"):nullptr;
            if(!runs||!runs->isArr())throw std::runtime_error("Invalid GitHub reply");
            const std::string prefix="https://github.com/michaelodorisio137-blip/bananaosotg/actions/runs/";
            std::string rid;
            for(auto& w:runs->arr){
                if(!w||w->str("display_title")!="AzeezOS AI "+id||w->str("status")!="completed"||w->str("conclusion")!="success")continue;
                auto candidate=w->str("html_url");
                if(candidate.rfind(prefix,0)!=0)continue;
                auto n=candidate.substr(prefix.size());
                if(n.empty()||n.size()>20||n.find_first_not_of("0123456789")!=std::string::npos)continue;
                rid=n;url=candidate;break;
            }
            if(rid.empty())throw std::runtime_error("No successful matching build to review");
            for(auto& w:runs->arr){
                if(!w||w->str("display_title")!="AzeezOS Approve "+rid)continue;
                if(w->str("status")!="completed"){message="Review already requested. Await protected reviewer.";ok=true;break;}
                if(w->str("conclusion")=="success"){message="Review signed. Tap Stage update.";ok=true;break;}
            }
            if(!ok){
                std::string payload="{\"ref\":\"azeezos-2.0\",\"inputs\":{\"approve_run\":"+aicheat::quoted(rid)+"}}";
                api("/actions/workflows/validate-custom.yml/dispatches",payload,status);
                if(status!=204&&status!=200)throw std::runtime_error("Review dispatch rejected (HTTP "+std::to_string(status)+")");
                message="Review requested. Approve in protected GitHub review environment, then Stage update.";ok=true;
            }
        }catch(const std::exception& e){message=e.what();}
        std::lock_guard<std::mutex> l(r->lock);r->id=id;r->ok=ok;r->message=message;r->url=url;r->done=true;
    }).detach();return r;
}
inline std::shared_ptr<Result> stage(std::string id,std::string data){
    auto r=std::make_shared<Result>();
    std::thread([r,id,data]{
        bool ok=false;std::string message;
        try{
            if(!validId(id))throw std::runtime_error("No active feature request");
            char output[]="/run/banana/azeez-stage-XXXXXX";
            int fd=mkstemp(output);if(fd<0)throw std::runtime_error("Could not create staging log");
            posix_spawn_file_actions_t actions;
            int e=posix_spawn_file_actions_init(&actions);
            if(e){close(fd);unlink(output);throw std::runtime_error("Could not create staging process");}
            posix_spawn_file_actions_adddup2(&actions,fd,1);
            posix_spawn_file_actions_adddup2(&actions,fd,2);
            posix_spawn_file_actions_addclose(&actions,fd);
            std::string python="/usr/bin/python3",script="/usr/libexec/banana/azeez-stage-ai.py";
            char* argv[]={python.data(),script.data(),const_cast<char*>(id.c_str()),const_cast<char*>(data.c_str()),nullptr};
            pid_t child=0;e=posix_spawn(&child,python.c_str(),&actions,nullptr,argv,environ);
            posix_spawn_file_actions_destroy(&actions);close(fd);
            int st=0;pid_t got=-1;
            if(!e){do{got=waitpid(child,&st,0);}while(got<0&&errno==EINTR);}
            std::ifstream log(output);std::getline(log,message);unlink(output);
            ok=!e&&got==child&&WIFEXITED(st)&&WEXITSTATUS(st)==0;
            if(message.empty())message=ok?"Update staged. Use System > Updates.":"Staging failed.";
            if(message.size()>240)message.resize(240);
        }catch(const std::exception& e){message=e.what();}
        std::lock_guard<std::mutex> l(r->lock);r->id=id;r->ok=ok;r->message=message;r->done=true;
    }).detach();return r;
}

}
