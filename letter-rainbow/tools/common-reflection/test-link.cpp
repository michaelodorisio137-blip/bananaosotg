#include "launch-link.h"
#include <cassert>
#include <sys/wait.h>
int main(int argc,char**argv){
 assert(argc==4);
 assert(MirrorLink::approved(true,"mastersystem","/usr/libexec/banana/run-retroarch genesis_plus_gx_wide %ROM%",false,false));
 assert(MirrorLink::approved(true,"gamegear","/usr/libexec/banana/run-bananafront genesis_plus_gx_wide %ROM%",false,false));
 assert(!MirrorLink::approved(true,"gamegear","/usr/libexec/banana/run-retroarch picodrive %ROM%",true,false));
 MirrorLink l;
 assert(l.open()&&l.child>=32&&(fcntl(l.child,F_GETFD)&FD_CLOEXEC));
 pid_t p=fork();assert(p>=0);
 if(!p){l.execChild();assert(!(fcntl(l.child,F_GETFD)&FD_CLOEXEC));execl("/bin/sh","sh",argv[1],argv[2],argv[3],(char*)nullptr);_exit(127);}
 l.parent();int status=0;assert(waitpid(p,&status,0)==p&&WIFEXITED(status)&&WEXITSTATUS(status)==0);
 int fd=l.takeOwner();char c=0;assert(recv(fd,&c,1,0)==1&&c=='x');close(fd);
}
