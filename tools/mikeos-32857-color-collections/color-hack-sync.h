#pragma once
#include <string>
#include <fstream>
#include <unistd.h>
#include <signal.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include <sys/prctl.h>
#include <fcntl.h>
#include <cerrno>
namespace colorqa {
// Only the idle frontend starts the worker. No modem, network or patching
// work persists into the emulator's critical path.
class Sync {
    pid_t pid=-1;
public:
    double due=0;
    Sync()=default;
    Sync(const Sync&)=delete;
    Sync& operator=(const Sync&)=delete;
    ~Sync(){stop();}
    bool active()const{return pid>0;}
    bool reap(){
        if(pid<=0)return false;
        int status=0;pid_t got=waitpid(pid,&status,WNOHANG);
        if(got==pid||(got<0&&errno==ECHILD)){pid=-1;return true;}
        return false;
    }
    void stop(){
        if(pid<=0||reap())return;
        // Set the process group in both parent and child; kill all subprocesses
        // if a future archive decoder starts one.
        kill(-pid,SIGTERM);kill(pid,SIGTERM);
        for(int i=0;i<5;i++){if(reap())return;usleep(1000);}
        kill(-pid,SIGKILL);kill(pid,SIGKILL);
        int status=0;
        while(waitpid(pid,&status,0)<0&&errno==EINTR){}
        pid=-1;
    }
    bool start(const std::string& romroot,const std::string& data){
        if(active()||access("/usr/libexec/banana/color_hacks.py",R_OK)||access("/usr/bin/python3",X_OK))return false;
        const std::string state=data+"/color-hacks";
        std::string second;std::ifstream f("/run/banana/sd2/roms");std::getline(f,second);
        if(second==romroot||second.empty()||second[0]!='/')second.clear();
        const pid_t parent=getpid();
        pid=fork();
        if(pid==0){
            setpgid(0,0);prctl(PR_SET_PDEATHSIG,SIGTERM);if(getppid()!=parent)_exit(1);
            setpriority(PRIO_PROCESS,0,19);
            int fd=open("/dev/null",O_RDWR|O_CLOEXEC);if(fd>=0){dup2(fd,STDIN_FILENO);dup2(fd,STDOUT_FILENO);dup2(fd,STDERR_FILENO);if(fd>2)close(fd);}
            const char* py="/usr/bin/python3",*script="/usr/libexec/banana/color_hacks.py",*catalog="/usr/share/banana/color-hacks.json";
            if(second.empty())execl(py,py,script,"--catalog",catalog,"--rom-root",romroot.c_str(),"--state",state.c_str(),(char*)nullptr);
            else execl(py,py,script,"--catalog",catalog,"--rom-root",romroot.c_str(),"--rom-root",second.c_str(),"--state",state.c_str(),(char*)nullptr);
            _exit(127);
        }
        if(pid>0){setpgid(pid,pid);return true;}
        return false;
    }
};
}
