/* SPDX-License-Identifier: MPL-2.0 */
/* F65 diagnostic: isolate where the F40-cf-bools CFPreferences sequence stops.
 * Every risky call runs in a forked child bounded by a watchdog process (not a
 * signal, which a gate runner may block), so a stuck child never blocks the
 * diagnostic. With an argument, runs that command as the bounded child.
 * Bounded on purpose: it can never hang a guest. */
#include <CoreFoundation/CoreFoundation.h>
#include <unistd.h>
#include <sys/wait.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <dirent.h>
#include <errno.h>
#include <time.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static CFStringRef diagApp;
static char **exec_argv;

static int run_bounded(const char *name, void (*fn)(void), int seconds) {
    printf("CALL %s begin\n", name);
    fflush(stdout);
    pid_t pid = fork();
    if (pid == 0) {
        fn();
        exit(0);
    }
    if (pid < 0) {
        printf("CALL %s fork-failed errno=%d\n", name, errno);
        fflush(stdout);
        return -1;
    }
    pid_t dog = fork();
    if (dog == 0) {
        sleep((unsigned)seconds);
        kill(pid, SIGKILL);
        _exit(0);
    }
    int status = 0;
    int gaveup = 0;
    time_t deadline = time(NULL) + seconds + 5;
    for (;;) {
        pid_t r = waitpid(pid, &status, WNOHANG);
        if (r == pid) break;
        if (r < 0 && errno != EINTR) break;
        if (time(NULL) > deadline) { gaveup = 1; break; }
        sleep(1);
    }
    if (dog > 0) {
        kill(dog, SIGKILL);
        waitpid(dog, NULL, 0);
    }
    if (gaveup) {
        printf("CALL %s TIMEOUT\n", name);
        fflush(stdout);
        return -1;
    }
    if (WIFEXITED(status)) printf("CALL %s done exit=%d\n", name, WEXITSTATUS(status));
    else if (WIFSIGNALED(status)) printf("CALL %s done signal=%d\n", name, WTERMSIG(status));
    fflush(stdout);
    return 0;
}

static void f_list(void) {
    const char *home = getenv("HOME");
    char path[1024];
    snprintf(path, sizeof path, "%s/Library/Preferences", home ? home : "/nonexistent");
    DIR *d = opendir(path);
    if (!d) {
        printf("PREFS-DIR %s open-failed errno=%d\n", path, errno);
        return;
    }
    struct dirent *e;
    int n = 0;
    while ((e = readdir(d)) != NULL && n < 50) {
        if (e->d_name[0] == '.') continue;
        char p2[1500];
        struct stat st;
        snprintf(p2, sizeof p2, "%s/%s", path, e->d_name);
        if (stat(p2, &st) == 0)
            printf("PREFS-FILE %s size=%lld mode=%o\n", e->d_name, (long long)st.st_size, (unsigned)st.st_mode);
        n++;
    }
    closedir(d);
    printf("PREFS-DIR entries=%d\n", n);
}

static void f_write(void) {
    const char *home = getenv("HOME");
    char path[1024];
    snprintf(path, sizeof path, "%s/Library/Preferences/.f65-write-test", home ? home : "/nonexistent");
    int fd = open(path, O_CREAT | O_WRONLY | O_TRUNC, 0644);
    if (fd < 0) {
        printf("WRITE-TEST open-failed errno=%d\n", errno);
        return;
    }
    ssize_t w = write(fd, "12345", 5);
    int e = errno;
    close(fd);
    unlink(path);
    printf("WRITE-TEST wrote=%ld errno=%d\n", (long)w, e);
}

static void f_copy(void) {
    CFTypeRef v = CFPreferencesCopyAppValue(CFSTR("k"), diagApp);
    if (v) CFRelease(v);
}

extern int gethostuuid(unsigned char *uuid_buf, const struct timespec *timeoutp);

static void f_hostuuid_inf(void) {
    unsigned char u[16];
    struct timespec ts = { 0, 0 };
    int r = gethostuuid(u, &ts);
    printf("GETHOSTUUID inf r=%d errno=%d\n", r, errno);
}

static void f_hostuuid_1s(void) {
    unsigned char u[16];
    struct timespec ts = { 1, 0 };
    int r = gethostuuid(u, &ts);
    printf("GETHOSTUUID 1s r=%d errno=%d\n", r, errno);
}

static void f_set(void) {
    CFPreferencesSetAppValue(CFSTR("k"), CFSTR("1"), diagApp);
}

static void f_sync(void) {
    CFPreferencesAppSynchronize(diagApp);
}

static void f_exec(void) {
    execv(exec_argv[0], exec_argv);
    _exit(127);
}

int main(int argc, char **argv) {
    diagApp = CFSTR("com.eden.f65.diag");
    printf("DIAG uid=%d home=%s\n", (int)getuid(), getenv("HOME") ? getenv("HOME") : "(null)");
    fflush(stdout);
    run_bounded("list-prefs-dir", f_list, 10);
    run_bounded("write-prefs-file", f_write, 10);
    run_bounded("gethostuuid-1s", f_hostuuid_1s, 10);
    run_bounded("gethostuuid-inf", f_hostuuid_inf, 10);
    run_bounded("CFPreferencesCopyAppValue", f_copy, 20);
    run_bounded("CFPreferencesSetAppValue", f_set, 20);
    run_bounded("CFPreferencesAppSynchronize", f_sync, 20);
    if (argc > 1) {
        exec_argv = &argv[1];
        run_bounded("exec-child", f_exec, 120);
    }
    printf("PREFS-DIAG DONE\n");
    fflush(stdout);
    return 0;
}
