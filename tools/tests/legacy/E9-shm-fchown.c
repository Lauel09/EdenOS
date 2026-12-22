/*
 * E9-shm-fchown -- host probe for WindowServer.m:360-380's fchown() on a
 * POSIX shm descriptor. The WS log "shmfd fchown failed: Invalid argument"
 * is benign only if the host behaves the same way. Built and run on the host
 * with Apple's SDK; no disassembly, no RE material.
 */
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <fcntl.h>

int main(void)
{
    const char *p = "/e9-shm-fchown-probe";
    shm_unlink(p);
    int fd = shm_open(p, O_RDWR | O_CREAT, 0600);
    printf("shm_open=%d errno=%s\n", fd, strerror(errno));
    if (fd >= 0) {
        if (ftruncate(fd, 4096) < 0)
            printf("ftruncate FAIL %s\n", strerror(errno));
        if (fchown(fd, getuid(), getgid()) < 0)
            printf("fchown FAIL %s\n", strerror(errno));
        else
            printf("fchown OK\n");
        struct stat st;
        if (fstat(fd, &st) == 0)
            printf("st uid=%d gid=%d mode=%o size=%lld\n",
                   (int)st.st_uid, (int)st.st_gid,
                   (unsigned)st.st_mode & 0777, (long long)st.st_size);
        close(fd);
        shm_unlink(p);
    }
    return 0;
}
