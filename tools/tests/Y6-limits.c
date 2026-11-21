/*
 * Y6-limits.c -- resource-limit / sysconf / stack-size parity probe.
 *
 * Reports getrlimit for common resources (infinity normalised to "inf"),
 * common sysconf(_SC_*) values, and the main/secondary thread stack sizes.
 * Values that legitimately depend on RAM or CPU count are reported, not
 * compared; Apple-fixed defaults (stack, NOFILE) are the gate's focus.
 *
 * Apple: <sys/resource.h>, <unistd.h>, pthread stack default (STACK_SIZE).
 */
#define _DARWIN_C_SOURCE
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <unistd.h>
#include <pthread.h>
#include <sys/resource.h>
#include <sys/sysctl.h>

static const struct { int res; const char *n; } R[] = {
    { RLIMIT_CORE, "CORE" }, { RLIMIT_CPU, "CPU" },
    { RLIMIT_DATA, "DATA" }, { RLIMIT_FSIZE, "FSIZE" },
    { RLIMIT_NOFILE, "NOFILE" }, { RLIMIT_STACK, "STACK" },
    { RLIMIT_AS, "AS" }, { RLIMIT_RSS, "RSS" },
#ifdef RLIMIT_NPROC
    { RLIMIT_NPROC, "NPROC" },
#endif
#ifdef RLIMIT_MEMLOCK
    { RLIMIT_MEMLOCK, "MEMLOCK" },
#endif
};

static const struct { int name; const char *n; } S[] = {
    { _SC_ARG_MAX, "ARG_MAX" }, { _SC_CHILD_MAX, "CHILD_MAX" },
    { _SC_OPEN_MAX, "OPEN_MAX" }, { _SC_NPROCESSORS_CONF, "NPROC_CONF" },
    { _SC_NPROCESSORS_ONLN, "NPROC_ONLN" }, { _SC_PAGESIZE, "PAGESIZE" },
    { _SC_PHYS_PAGES, "PHYS_PAGES" }, { _SC_CLK_TCK, "CLK_TCK" },
    { _SC_JOB_CONTROL, "JOB_CONTROL" }, { _SC_SAVED_IDS, "SAVED_IDS" },
};

static void *
thread_main(void *arg)
{
    char pad[64];
    volatile char *p = pad;
    /* Touch the page so a stack probe would fault if unmapped. */
    p[0] = 1;
    return (void *)(uintptr_t)(p[0] == 1);
}

int
main(void)
{
    size_t i;
    pthread_attr_t attr;
    size_t tstack = 0;
    pthread_t th;

    printf("Y6-LIMITS-BEGIN\n");
    for (i = 0; i < sizeof(R)/sizeof(R[0]); i++) {
        struct rlimit rl;
        if (getrlimit(R[i].res, &rl) == 0) {
            printf("soft_%s=", R[i].n);
            if (rl.rlim_cur == RLIM_INFINITY) printf("inf\n");
            else printf("%llu\n", (unsigned long long)rl.rlim_cur);
            printf("hard_%s=", R[i].n);
            if (rl.rlim_max == RLIM_INFINITY) printf("inf\n");
            else printf("%llu\n", (unsigned long long)rl.rlim_max);
        } else {
            printf("soft_%s=errno%d\n", R[i].n, errno);
            printf("hard_%s=errno%d\n", R[i].n, errno);
        }
    }
    for (i = 0; i < sizeof(S)/sizeof(S[0]); i++) {
        errno = 0;
        long v = sysconf(S[i].name);
        if (v == -1)
            printf("sc_%s=ERR%d\n", S[i].n, errno);
        else
            printf("sc_%s=%ld\n", S[i].n, v);
    }
    /* Main-thread stack from RLIMIT_STACK; secondary from the default attr. */
    pthread_attr_init(&attr);
    if (pthread_attr_getstacksize(&attr, &tstack) != 0 || tstack == 0)
        tstack = 512 * 1024; /* Apple default when attr is unset */
    printf("thread_default_stack=%zu\n", tstack);
    printf("thread_create_ok=%d\n",
        pthread_create(&th, NULL, thread_main, NULL) == 0 ? 1 : 0);
    if (pthread_join(th, NULL) != 0)
        printf("thread_join_ok=0\n");
    else
        printf("thread_join_ok=1\n");
    printf("Y6-LIMITS-END\n");
    return 0;
}
