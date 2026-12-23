#pragma once
#include <cerrno>
#include <csignal>
#include <fcntl.h>
#include <sys/wait.h>
#include <unistd.h>
#include <string>
#include <cctype>
#include <chrono>
#include <vector>
namespace banana::modnative {
inline std::vector<std::string> phoneModChoices(){return {"Boot Normally","Search Mods","Enter Plaza API key","Enter from phone"};}
class PhoneEntry {
 public:
    enum State { Idle, Starting, Ready, Saved, Failed, Expired };
    State state=Idle;
    std::string host,code;
    PhoneEntry()=default;
    PhoneEntry(const PhoneEntry&)=delete;
    PhoneEntry& operator=(const PhoneEntry&)=delete;
    ~PhoneEntry(){ cancel(); }
    bool start(const std::string& stateDir,const char* script="/usr/libexec/banana/plaza/phone-entry.py"){
        cancel();
        int p[2];
        if(pipe2(p,O_CLOEXEC)){state=Failed;return false;}
        const char* dir=stateDir.c_str();
        pid=fork();
        if(pid==0){
            close(p[0]);
            if(dup2(p[1],STDOUT_FILENO)<0)_exit(126);
            close(p[1]);
            // Only fixed script and directory, never the secret or code.
            execl("/usr/bin/python3","python3",script,"--state",dir,(char*)nullptr);
            _exit(127);
        }
        close(p[1]);
        if(pid<0){close(p[0]);state=Failed;return false;}
        fd=p[0];
        if(fcntl(fd,F_SETFL,O_NONBLOCK)<0){cancel();state=Failed;return false;}
        started=std::chrono::steady_clock::now();state=Starting;return true;
    }
    void cancel(){
        if(fd>=0){close(fd);fd=-1;}
        if(pid>0){
            pid_t live;
            do{live=waitpid(pid,nullptr,WNOHANG);}while(live<0&&errno==EINTR);
            if(live==0){
                kill(pid,SIGTERM);
                while(waitpid(pid,nullptr,0)<0&&errno==EINTR){}
            }
            pid=-1;
        }
        state=Idle;buffer.clear();host.clear();code.clear();
    }
    bool refresh(){
        if(fd<0)return false;
        if((state==Ready||state==Starting)&&std::chrono::steady_clock::now()-started>std::chrono::seconds(185)){cancel();state=Expired;return true;}
        State before=state;
        char chunk[128];
        for(unsigned i=0;i<4;++i){
            ssize_t n=read(fd,chunk,sizeof chunk);
            if(n>0){
                buffer.append(chunk,size_t(n));
                if(buffer.size()>512){cancel();state=Failed;return true;}
                size_t pos;
                while((pos=buffer.find('\n'))!=std::string::npos){
                    auto line=buffer.substr(0,pos);buffer.erase(0,pos+1);
                    if(line.rfind("READY ",0)==0&&state==Starting){
                        size_t split=line.find(' ',6);
                        if(split!=std::string::npos){
                            host=line.substr(6,split-6);code=line.substr(split+1);
                            if(host.size()>=9&&host.size()<=21&&host.find(':')!=std::string::npos&&
                               host.find_first_not_of("0123456789.:")==std::string::npos&&
                               code.size()==8&&code.find_first_not_of("0123456789")==std::string::npos){state=Ready;continue;}
                        }
                        cancel();state=Failed;return true;
                    }
                    if(line=="SAVED")state=Saved;
                    else if(line=="EXPIRED")state=Expired;
                    else if(line=="FAILED")state=Failed;
                }
            }else if(n==0){
                close(fd);fd=-1;
                if(state==Starting||state==Ready)state=(std::chrono::steady_clock::now()-started>=std::chrono::seconds(180))?Expired:Failed;
                // Reap; child already closed stdout on exit.
                if(pid>0){
                    while(waitpid(pid,nullptr,0)<0&&errno==EINTR){}
                    pid=-1;
                }
                break;
            }else if(errno!=EAGAIN&&errno!=EWOULDBLOCK&&errno!=EINTR){
                cancel();state=Failed;return true;
            }else break;
        }
        return state!=before;
    }
 private:
    std::chrono::steady_clock::time_point started{};
    pid_t pid=-1;
    int fd=-1;
    std::string buffer;
};
}

