#define _GNU_SOURCE 1
#define OS_LINUX 1
#include <assert.h>
#include <stdlib.h>
static const char* test_dir;
#define MIKEOS_ASSIST_TRACE_DIR test_dir
#include "../source/custom/MikeOSAssistTrace.h"
static void status(int dir, const char* s) {
   int fd=openat(dir,"status",O_CREAT|O_TRUNC|O_WRONLY|O_NOFOLLOW,0600);
   assert(fd>=0);
   assert(write(fd,s,strlen(s))==(ssize_t)strlen(s));
   assert(close(fd)==0);
}
int main(void) {
  char path[]="/tmp/mikeos-trace-fixture-XXXXXX";test_dir=mkdtemp(path);assert(test_dir);
  int dir=open(test_dir,O_DIRECTORY|O_RDONLY);assert(dir>=0);
  assert(mikeos_trace_open_active()<0);
  status(dir,"Ready - waiting for pairing\n");assert(mikeos_trace_open_active()<0);
  status(dir,"Connected - remote assistance active\n");
  int auth=mikeos_trace_open_active();assert(auth>=0);
  assert(!mikeos_trace_write(auth,"n64-geometry-v1","",0));
  assert(mikeos_trace_write(auth,"n64-geometry-v1","1 2 3\n",6));
  struct stat st;assert(fstatat(auth,"n64-geometry-v1",&st,0)==0);
  assert(st.st_size==6 && (st.st_mode&0777)==0600);
  char b[64]={0};
  int f=openat(auth,"n64-geometry-v1",O_RDONLY);assert(f>=0);
  assert(read(f,b,sizeof b)==6);assert(strcmp(b,"1 2 3\n")==0);close(f);
  // The stale reader sees the old complete inode even after replacement.
  int old=openat(auth,"n64-geometry-v1",O_RDONLY);assert(old>=0);
  assert(mikeos_trace_write(auth,"n64-geometry-v1","4 5 6\n",6));
  memset(b,0,sizeof b);assert(read(old,b,sizeof b)==6);assert(strcmp(b,"1 2 3\n")==0);close(old);
  int newf=openat(auth,"n64-geometry-v1",O_RDONLY);assert(newf>=0);
  memset(b,0,sizeof b);assert(read(newf,b,sizeof b)==6);assert(strcmp(b,"4 5 6\n")==0);close(newf);
  status(dir,"Stopped by paired controller\n");assert(mikeos_trace_open_active()<0);
  // Refuse world-readable session directory and symlink status.
  status(dir,"Connected - remote assistance active\n");assert(chmod(test_dir,0755)==0);assert(mikeos_trace_open_active()<0);
  assert(chmod(test_dir,0700)==0);assert(unlinkat(dir,"status",0)==0);
  assert(symlinkat("/etc/passwd",dir,"status")==0);assert(mikeos_trace_open_active()<0);
  assert(unlinkat(dir,"status",0)==0);
  assert(unlinkat(dir,"n64-geometry-v1",0)==0);close(auth);close(dir);assert(rmdir(test_dir)==0);
  puts("PASS inactive/active opt-in, bounded atomic replacement, 0600, directory/symlink guard, disconnected refusal");
}
