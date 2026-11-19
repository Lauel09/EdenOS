/*
 * w4-layout.c - ABI layout probe.  Prints sizeof/offsetof for public structs
 * and the values of key constants in a stable KEY=value format.  Build the
 * same source against Apple's SDK (host) and ravyn's SDK (guest) and diff the
 * output: any difference is a binary-compatibility defect.
 *
 * Host:  clang -arch x86_64 -isysroot $SDK -o w4layout-host w4-layout.c
 * Guest: $TOOLS/clang --sysroot=$RAVYN_SDKROOT -mmacos-version-min=10.15 \
 *            -o w4layout w4-layout.c -L$SYSROOT/usr/lib -lSystem
 */
#ifndef _XOPEN_SOURCE
#define _XOPEN_SOURCE 700
#endif
#include <stdio.h>
#include <stddef.h>
#include <limits.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <fcntl.h>
#include <errno.h>
#include <signal.h>
#include <dirent.h>
#include <netinet/in.h>
#include <pthread.h>
#include <ucontext.h>
#if defined(__has_include)
# if __has_include(<mach/message.h>)
#  include <mach/message.h>
#  define HAVE_MACH 1
# endif
# if __has_include(<sys/event.h>)
#  include <sys/event.h>
#  define HAVE_KEVENT 1
# endif
#else
# include <mach/message.h>
# include <sys/event.h>
# define HAVE_MACH 1
# define HAVE_KEVENT 1
#endif

#define P_SZ(t)   printf("sizeof.%s=%zu\n", #t, sizeof(t))
#define P_OFF(t,f) printf("offsetof.%s.%s=%zu\n", #t, #f, offsetof(t, f))
#define P_CONST(c) printf("const.%s=%lld\n", #c, (long long)(c))

int main(void) {
    /* fundamental types */
    P_SZ(char); P_SZ(short); P_SZ(int); P_SZ(long); P_SZ(long long);
    P_SZ(float); P_SZ(double); P_SZ(void *); P_SZ(size_t); P_SZ(off_t);
    P_SZ(time_t); P_SZ(pid_t); P_SZ(pthread_t);

    /* public structs */
    P_SZ(struct stat);
    P_OFF(struct stat, st_mode);
    P_OFF(struct stat, st_size);
    P_OFF(struct stat, st_blocks);
    P_SZ(struct dirent);
    P_OFF(struct dirent, d_name);
    P_SZ(struct sigaction);
    P_OFF(struct sigaction, __sigaction_u);
    P_SZ(struct timeval);
    P_SZ(struct timespec);
    P_SZ(struct sockaddr);
    P_OFF(struct sockaddr, sa_family);
    P_SZ(struct sockaddr_in);
    P_OFF(struct sockaddr_in, sin_port);
    P_OFF(struct sockaddr_in, sin_addr);
    P_SZ(struct sockaddr_in6);
    P_SZ(pthread_attr_t);
    P_SZ(ucontext_t);
#ifdef HAVE_MACH
    P_SZ(mach_msg_header_t);
    P_OFF(mach_msg_header_t, msgh_size);
    P_OFF(mach_msg_header_t, msgh_remote_port);
#endif
#ifdef HAVE_KEVENT
    P_SZ(struct kevent64_s);
    P_OFF(struct kevent64_s, ident);
    P_OFF(struct kevent64_s, filter);
#endif

    /* key constants */
    P_CONST(O_RDONLY); P_CONST(O_WRONLY); P_CONST(O_RDWR);
    P_CONST(O_CREAT); P_CONST(O_TRUNC); P_CONST(O_APPEND);
    P_CONST(O_NONBLOCK);
#ifdef O_CLOEXEC
    P_CONST(O_CLOEXEC);
#endif
#ifdef O_NOFOLLOW
    P_CONST(O_NOFOLLOW);
#endif
    P_CONST(EINVAL); P_CONST(ENOENT); P_CONST(EPIPE); P_CONST(EAGAIN);
    P_CONST(SIGINT); P_CONST(SIGTERM); P_CONST(SIGSEGV); P_CONST(SIGBUS);
    P_CONST(F_SETFL); P_CONST(F_GETFL); P_CONST(F_DUPFD_CLOEXEC);
#ifdef PTHREAD_STACK_MIN
    P_CONST(PTHREAD_STACK_MIN);
#else
    printf("const.PTHREAD_STACK_MIN=unavailable\n");
#endif
    return 0;
}
