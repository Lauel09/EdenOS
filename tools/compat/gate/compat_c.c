/* compat_c -- A15 host-SDK-built plain C CLI for the arm64 compatibility gate.
 *
 * Built on the macOS host with the real SDK (not our SDK), so its imports
 * are exactly what a stock macOS C tool imports. Prints deterministic
 * values; A15-C-OK only after every group ran. */
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <pthread.h>
#include <setjmp.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

static jmp_buf jb;

static int cmp_int(const void *a, const void *b)
{
    return *(const int *)a - *(const int *)b;
}

static void *thread_main(void *arg)
{
    int *v = (int *)arg;
    *v += 7;
    return arg;
}

/* > 4 KiB frame: forces the compiler to emit a ___chkstk_darwin call, the
 * Darwin arm64 stack-probe helper exported by libsystem_pthread. */
__attribute__((noinline)) static int bigframe(int seed)
{
    volatile unsigned char buf[64 * 1024];
    unsigned i;
    for (i = 0; i < sizeof buf; i += 4096)
        buf[i] = (unsigned char)(seed + i / 4096);
    int sum = 0;
    for (i = 0; i < sizeof buf; i += 4096)
        sum += buf[i];
    return sum;
}

int main(int argc, char **argv)
{
    printf("A15-C-START argc=%d\n", argc);
    fflush(stdout);

    /* string + memory */
    char buf[128];
    snprintf(buf, sizeof buf, "%s-%d", "eden", 42);
    if (strcmp(buf, "eden-42") != 0 || strlen(buf) != 7 ||
        memcmp(buf, "eden", 4) != 0)
        return printf("A15-C-STR-FAIL\n"), 1;
    printf("A15-C-STR-OK\n");

    /* malloc, qsort, bsearch */
    int *v = malloc(8 * sizeof *v);
    for (int i = 0; i < 8; i++)
        v[i] = 7 - i;
    qsort(v, 8, sizeof *v, cmp_int);
    int key = 3;
    int *found = bsearch(&key, v, 8, sizeof *v, cmp_int);
    if (!found || *found != 3)
        return printf("A15-C-SORT-FAIL\n"), 1;
    free(v);
    printf("A15-C-SORT-OK\n");

    /* large stack frame -> ___chkstk_darwin */
    if (bigframe(7) != 232)
        return printf("A15-C-BIGFRAME-FAIL %d\n", bigframe(7)), 1;
    printf("A15-C-BIGFRAME-OK\n");


    /* stdio on a real file */
    const char *path = "/tmp/a15-compat-c.txt";
    FILE *f = fopen(path, "w");
    if (!f)
        return printf("A15-C-FOPEN-FAIL errno=%d\n", errno), 1;
    fprintf(f, "line one\nline two\n");
    fclose(f);
    f = fopen(path, "r");
    if (!f || !fgets(buf, sizeof buf, f) || strcmp(buf, "line one\n") != 0)
        return printf("A15-C-FREAD-FAIL\n"), 1;
    fclose(f);
    remove(path);
    printf("A15-C-FILE-OK\n");

    /* POSIX fd I/O */
    int fd = open("/tmp/a15-compat-fd.txt", O_RDWR | O_CREAT | O_TRUNC, 0600);
    if (fd < 0 || write(fd, "abc", 3) != 3 || lseek(fd, 0, SEEK_SET) != 0 ||
        read(fd, buf, 3) != 3 || memcmp(buf, "abc", 3) != 0)
        return printf("A15-C-FD-FAIL errno=%d\n", errno), 1;
    close(fd);
    unlink("/tmp/a15-compat-fd.txt");
    printf("A15-C-FD-OK\n");

    /* environment / ids / cwd */
    if (getenv("PATH") == NULL || getpid() <= 0 || getuid() < 0)
        return printf("A15-C-ENV-FAIL\n"), 1;
    if (getcwd(buf, sizeof buf) == NULL || buf[0] != '/')
        return printf("A15-C-CWD-FAIL\n"), 1;
    printf("A15-C-ENV-OK\n");

    /* pthread */
    pthread_t th;
    int tv = 1;
    if (pthread_create(&th, NULL, thread_main, &tv) != 0 ||
        pthread_join(th, NULL) != 0 || tv != 8)
        return printf("A15-C-PTHREAD-FAIL\n"), 1;
    printf("A15-C-PTHREAD-OK\n");

    /* libm */
    double d = sqrt(81.0) + pow(2.0, 10.0);
    if (d < 1024.9 || d > 1033.1)
        return printf("A15-C-MATH-FAIL %.3f\n", d), 1;
    printf("A15-C-MATH-OK\n");

    /* time: API consistency (the guest epoch is a platform property; the
     * contract is that time() and gettimeofday() read the same clock). */
    struct timeval now;
    time_t t = time(NULL);
    gettimeofday(&now, NULL);
    printf("A15-C-TIME t=%lld gtod=%lld\n", (long long)t, (long long)now.tv_sec);
    if (t <= 0 || now.tv_sec <= 0 ||
        (t > now.tv_sec ? t - now.tv_sec : now.tv_sec - t) > 2)
        return printf("A15-C-TIME-FAIL\n"), 1;
    printf("A15-C-TIME-OK\n");

    /* setjmp/longjmp + signal */
    signal(SIGPIPE, SIG_IGN);
    if (setjmp(jb) == 0) {
        longjmp(jb, 5);
    } else {
        printf("A15-C-JUMP-OK\n");
    }

    /* directory iteration */
    DIR *dir = opendir("/usr/local/bin");
    if (!dir)
        return printf("A15-C-OPENDIR-FAIL errno=%d\n", errno), 1;
    int n = 0;
    struct dirent *de;
    while ((de = readdir(dir)) != NULL)
        n++;
    closedir(dir);
    if (n < 1)
        return printf("A15-C-READDIR-FAIL\n"), 1;
    printf("A15-C-DIR-OK\n");

    printf("A15-C-OK\n");
    fflush(stdout);
    return 0;
}
