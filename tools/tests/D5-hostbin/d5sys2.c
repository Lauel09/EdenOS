/*
 * d5sys2.c -- deeper libSystem/dyld probes for the D5 suite.
 * Built on the host with Apple's SDK for x86_64, run unchanged in the guest.
 * ASCII-only output; every line is prefixed "D5P:<probe>:".
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>
#include <signal.h>
#include <pthread.h>
#include <time.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <mach-o/dyld.h>

#ifdef CASE_MMAP
int main(void)
{
    void *p = mmap(NULL, 4096, PROT_READ | PROT_WRITE,
                   MAP_PRIVATE | MAP_ANON, -1, 0);
    if (p == MAP_FAILED) { printf("D5P:mmap:fail=%d\n", errno); return 1; }
    memset(p, 0x11, 4096);
    int ok = ((unsigned char *)p)[0] == 0x11 && ((unsigned char *)p)[4095] == 0x11;
    munmap(p, 4096);
    printf("D5P:mmap:ok=%s size=4096\n", ok ? "yes" : "no");
    return ok ? 0 : 1;
}
#endif

#ifdef CASE_SOCKET
int main(void)
{
    int sv[2];
    if (socketpair(AF_UNIX, SOCK_STREAM, 0, sv) != 0) {
        printf("D5P:socket:fail=%d\n", errno); return 1;
    }
    ssize_t w = write(sv[0], "d5", 2);
    char buf[8];
    ssize_t n = read(sv[1], buf, sizeof(buf));
    close(sv[0]); close(sv[1]);
    printf("D5P:socket:write=%zd read=%zd bytes=%.*s\n", w, n, (int)n, buf);
    return 0;
}
#endif

#ifdef CASE_FORKEXEC
int main(void)
{
    pid_t pid = fork();
    if (pid == 0) {
        execl("/usr/bin/true", "true", (char *)NULL);
        _exit(99);
    }
    if (pid < 0) { printf("D5P:forkexec:forkfail=%d\n", errno); return 1; }
    int st = 0;
    waitpid(pid, &st, 0);
    printf("D5P:forkexec:exited=%d status=%d\n",
           WIFEXITED(st) ? 1 : 0, WIFEXITED(st) ? WEXITSTATUS(st) : -1);
    return 0;
}
#endif

#ifdef CASE_PTHREADCOND
static pthread_mutex_t d5_m = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t d5_c = PTHREAD_COND_INITIALIZER;
static int d5_ready;
static void *d5_waiter(void *arg)
{
    (void)arg;
    pthread_mutex_lock(&d5_m);
    while (!d5_ready) pthread_cond_wait(&d5_c, &d5_m);
    pthread_mutex_unlock(&d5_m);
    return NULL;
}
int main(void)
{
    pthread_t t;
    if (pthread_create(&t, NULL, d5_waiter, NULL) != 0) {
        printf("D5P:cond:createfail\n"); return 1;
    }
    pthread_mutex_lock(&d5_m);
    d5_ready = 1;
    pthread_cond_signal(&d5_c);
    pthread_mutex_unlock(&d5_m);
    pthread_join(t, NULL);
    printf("D5P:cond:signalled=%d\n", d5_ready);
    return d5_ready == 1 ? 0 : 1;
}
#endif

#ifdef CASE_TZ
int main(void)
{
    setenv("TZ", "UTC", 1);
    tzset();
    time_t t = 0;
    struct tm *l = localtime(&t);
    char buf[64];
    strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S %Z", l);
    printf("D5P:tz:epoch0=%s\n", buf);
    return 0;
}
#endif

#ifdef CASE_DYLDAPI
int main(void)
{
    uint32_t n = _dyld_image_count();
    const char *first = n ? _dyld_get_image_name(0) : NULL;
    printf("D5P:dyld:multi=%s main=%s\n", n >= 1 ? "yes" : "no",
           first && strstr(first, "d5_dyld") ? "yes" : "other");
    return 0;
}
#endif

/* A weak-import symbol no library defines must bind to NULL, not fail load. */
extern int d5_symbol_that_does_not_exist(void) __attribute__((weak_import));
#ifdef CASE_WEAK
int main(void)
{
    printf("D5P:weak:present=%s\n",
           d5_symbol_that_does_not_exist ? "yes" : "no");
    return 0;
}
#endif

/* Built universal (x86_64 + arm64) so the guest must select the x86_64 slice. */
#ifdef CASE_FAT
/* Output is deliberately slice-independent: the host runs the arm64 slice
 * under Rosetta/natively while the guest runs x86_64.  The binary itself is
 * universal; build.sh verifies both slices with lipo. */
int main(void)
{
    printf("D5P:fat:ok=yes value=%d\n", 6 * 7);
    return 0;
}
#endif
