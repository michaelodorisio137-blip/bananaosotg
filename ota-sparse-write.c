/* Create a sparse file from a verified decompression stream. */
#define _FILE_OFFSET_BITS 64
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <sys/stat.h>
int main(int argc, char **argv) {
    if (argc != 2) return 2;
    int fd = open(argv[1], O_WRONLY|O_CREAT|O_TRUNC|O_NOFOLLOW, 0600);
    if (fd < 0) { perror("open"); return 1; }
    unsigned char b[4096];
    off_t total = 0;
    for (;;) {
        size_t n = fread(b,1,sizeof b,stdin);
        if (n == 0) { if (ferror(stdin)) goto fail; break; }
        total += (off_t)n;
        if (total > (off_t)512*1024*1024) goto fail;
        unsigned nz = 0;
        for (size_t i=0;i<n;i++) nz |= b[i];
        if (!nz) { if (lseek(fd,(off_t)n,SEEK_CUR)<0) goto fail; }
        else {
            size_t off=0;
            while (off<n) {
                ssize_t k=write(fd,b+off,n-off);
                if (k<0 && errno==EINTR) continue;
                if (k<=0) goto fail;
                off+=(size_t)k;
            }
        }
    }
    if (ftruncate(fd,total)<0 || fsync(fd)<0 || close(fd)<0) return 1;
    return 0;
fail:
    perror("sparse write");
    close(fd);
    return 1;
}
