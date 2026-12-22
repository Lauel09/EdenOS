/*
 * d5sys.c -- libSystem probes for the D5 host-binary suite.
 *
 * Each binary is built on the HOST with the host SDK (xcrun clang -arch
 * x86_64 -isysroot $(xcrun --show-sdk-path)) and copied into the guest
 * unchanged.  Select one case with -DCASE_<NAME>.  Every output line is
 * prefixed "D5P:<probe>:" so a serial gate can extract it; all output is
 * ASCII (the QEMU console in this lab is 7-bit).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>
#include <fcntl.h>
#include <limits.h>
#include <locale.h>
#include <signal.h>
#include <pthread.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>

#ifdef CASE_FILES
int main(void)
{
    const char *p = "/private/tmp/d5-files-probe";
    unlink(p);
    int fd = open(p, O_CREAT | O_WRONLY | O_TRUNC, 0644);
    if (fd < 0) { printf("D5P:files:openfail=%d\n", errno); return 1; }
    ssize_t w = write(fd, "hello-d5", 8);
    close(fd);
    struct stat st;
    if (stat(p, &st) != 0) { printf("D5P:files:statfail=%d\n", errno); return 1; }
    printf("D5P:files:written=%zd size=%lld\n", w, (long long)st.st_size);
    int rd = open(p, O_RDONLY);
    char buf[32];
    ssize_t n = read(rd, buf, sizeof(buf));
    close(rd);
    printf("D5P:files:read=%zd bytes=%.*s\n", n, (int)n, buf);
    unlink(p);
    printf("D5P:files:unlinked=%s\n", access(p, F_OK) == 0 ? "no" : "yes");
    return 0;
}
#endif

#ifdef CASE_PROC
int main(void)
{
    pid_t pid = fork();
    if (pid == 0) {
        printf("D5P:proc:child-hello\n");
        fflush(stdout);
        _exit(42);
    }
    if (pid < 0) { printf("D5P:proc:forkfail=%d\n", errno); return 1; }
    int st = 0;
    waitpid(pid, &st, 0);
    printf("D5P:proc:exited=%d status=%d\n", WIFEXITED(st) ? 1 : 0,
           WIFEXITED(st) ? WEXITSTATUS(st) : -1);
    return 0;
}
#endif

#ifdef CASE_SIGNAL
static volatile sig_atomic_t d5_got;
static void d5_handler(int s) { d5_got = s; }
int main(void)
{
    d5_got = 0;
    if (signal(SIGUSR1, d5_handler) == SIG_ERR) {
        printf("D5P:signal:signalfail\n"); return 1;
    }
    raise(SIGUSR1);
    printf("D5P:signal:got=%d\n", (int)d5_got);
    return 0;
}
#endif

#ifdef CASE_PTHREAD
static long d5_sum;
static pthread_mutex_t d5_mu = PTHREAD_MUTEX_INITIALIZER;
static void *d5_worker(void *arg)
{
    long v = (long)arg;
    pthread_mutex_lock(&d5_mu);
    d5_sum += v;
    pthread_mutex_unlock(&d5_mu);
    return NULL;
}
int main(void)
{
    pthread_t t[4];
    int made = 0;
    for (long i = 0; i < 4; i++)
        if (pthread_create(&t[i], NULL, d5_worker, (void *)(i + 1)) == 0) made++;
    for (int i = 0; i < made; i++) pthread_join(t[i], NULL);
    printf("D5P:pthread:made=%d sum=%ld\n", made, d5_sum);
    return made == 4 && d5_sum == 10 ? 0 : 1;
}
#endif

#ifdef CASE_TIME
int main(void)
{
    time_t t = 0;
    struct tm *g = gmtime(&t);
    char buf[64];
    strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", g);
    printf("D5P:time:epoch0=%s\n", buf);
    printf("D5P:time:diff=%.6f\n", difftime(100.0, 50.0));
    return 0;
}
#endif

#ifdef CASE_LOCALE
int main(void)
{
    char buf[64];
    setlocale(LC_ALL, "C");
    snprintf(buf, sizeof(buf), "%d %ld %.2f", 1234, 5678L, 1.25);
    printf("D5P:locale:c=%s\n", buf);
    struct lconv *lc = localeconv();
    printf("D5P:locale:decimal=%s\n", lc && lc->decimal_point ? lc->decimal_point : "null");
    printf("D5P:locale:strtod=%.2f\n", strtod("2.50", NULL));
    return 0;
}
#endif

#ifdef CASE_ENV
int main(void)
{
    int s = setenv("D5_PROBE_VAR", "d5value", 1);
    const char *v = getenv("D5_PROBE_VAR");
    printf("D5P:env:set=%d val=%s\n", s, v ? v : "null");
    unsetenv("D5_PROBE_VAR");
    v = getenv("D5_PROBE_VAR");
    printf("D5P:env:after=%s\n", v ? v : "null");
    return 0;
}
#endif

#ifdef CASE_MALLOC
int main(void)
{
    void *p = malloc(64);
    if (!p) { printf("D5P:malloc:fail\n"); return 1; }
    memset(p, 0x5a, 64);
    void *q = realloc(p, 128);
    printf("D5P:malloc:realloc=%s zero=%s\n", q ? "ok" : "fail",
           malloc(0) ? "nonnull" : "null");
    free(q);
    return 0;
}
#endif

#ifdef CASE_STDIO
int main(void)
{
    int a = 0, b = 0;
    int n = sscanf("12 34", "%d %d", &a, &b);
    printf("D5P:stdio:vals=%d,%d n=%d\n", a, b, n);
    char buf[64];
    snprintf(buf, sizeof(buf), "%04d-%s", 7, "x");
    printf("D5P:stdio:fmt=%s\n", buf);
    return 0;
}
#endif

#ifdef CASE_ERRNO
int main(void)
{
    errno = 0;
    int fd = open("/private/tmp/d5-no-such-file-xyzzy", O_RDONLY);
    int e = errno;
    printf("D5P:errno:open=%d errno=%d msg=%s\n", fd < 0 ? -1 : 0, e, strerror(e));
    return fd < 0 ? 0 : 1;
}
#endif

#ifdef CASE_PATH
int main(void)
{
    char *r = realpath("/etc", NULL);
    printf("D5P:path:etc=%s\n", r ? r : "null");
    free(r);
    printf("D5P:path:binX=%s\n", access("/usr/local/bin", X_OK) == 0 ? "yes" : "no");
    return 0;
}
#endif
