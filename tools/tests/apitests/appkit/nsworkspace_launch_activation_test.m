/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * Host macOS oracle + EdenOS guest apitest for NSWorkspace single-instance
 * launch/activation semantics (P2-LIVE-76).
 *
 * Dual-mode binary:
 *   - When invoked with basename "NSWSLaunchTarget", acts as a minimal helper
 *     process inside a temporary .app bundle, recording its PID and arguments
 *     into <bundle-parent>/helper.log and sleeping until SIGTERM/SIGINT.
 *   - Otherwise, stages NSWSLaunchTarget.app in /tmp and exercises
 *     launchApplicationAtURL:options:configuration:error:, launchApplication:,
 *     and openApplicationAtURL:configuration:completionHandler:.
 */
#import <AppKit/AppKit.h>
#import <Foundation/Foundation.h>
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <libgen.h>
#include <limits.h>
#include <mach-o/dyld.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/sysctl.h>
#include <sys/wait.h>
#include <unistd.h>

static volatile sig_atomic_t g_helper_stop = 0;

static void helper_sig_handler(int sig) {
    (void)sig;
    g_helper_stop = 1;
}

static int run_helper_mode(int argc, char **argv) {
    signal(SIGTERM, helper_sig_handler);
    signal(SIGINT, helper_sig_handler);

    char self_path[PATH_MAX];
    uint32_t sz = (uint32_t)sizeof(self_path);
    if (_NSGetExecutablePath(self_path, &sz) != 0) {
        snprintf(self_path, sizeof(self_path), "%s", argv[0]);
    }
    char resolved[PATH_MAX];
    const char *base_path = realpath(self_path, resolved) ? resolved : self_path;

    /* base_path = <tmpdir>/NSWSLaunchTarget.app/Contents/MacOS/NSWSLaunchTarget */
    char dirbuf[PATH_MAX];
    snprintf(dirbuf, sizeof(dirbuf), "%s", base_path);
    char *p = dirbuf;
    for (int i = 0; i < 4; i++) {
        char *slash = strrchr(p, '/');
        if (slash != NULL) {
            *slash = '\0';
        }
    }

    char log_path[PATH_MAX];
    snprintf(log_path, sizeof(log_path), "%s/helper.log", dirbuf);

    int fd = open(log_path, O_WRONLY | O_CREAT | O_APPEND, 0644);
    if (fd >= 0) {
        char line[1024];
        int n = snprintf(line, sizeof(line), "PID=%d ARGC=%d", (int)getpid(), argc);
        for (int i = 1; i < argc && n < (int)sizeof(line) - 2; i++) {
            n += snprintf(line + n, sizeof(line) - (size_t)n, " ARG%d=%s", i, argv[i]);
        }
        if (n < (int)sizeof(line) - 1) {
            line[n++] = '\n';
        }
        (void)write(fd, line, (size_t)n);
        close(fd);
    }

    for (int i = 0; i < 600 && !g_helper_stop; i++) {
        usleep(50000);
    }
    return 0;
}

typedef int (*proc_pidpath_fn)(int pid, void *buffer, uint32_t buffersize);

static int list_matching_pids(const char *canonical_exec, pid_t *out_pids, int max_pids) {
    static proc_pidpath_fn fn = NULL;
    static int resolved_fn = 0;
    if (!resolved_fn) {
        fn = (proc_pidpath_fn)dlsym(RTLD_DEFAULT, "proc_pidpath");
        resolved_fn = 1;
    }
    if (fn == NULL || canonical_exec == NULL || canonical_exec[0] == '\0') {
        return 0;
    }

    int mib[4] = {CTL_KERN, KERN_PROC, KERN_PROC_ALL, 0};
    size_t len = 0;
    if (sysctl(mib, 4, NULL, &len, NULL, 0) != 0 || len == 0) {
        return 0;
    }
    len += len / 4 + 4096;
    struct kinfo_proc *procs = (struct kinfo_proc *)malloc(len);
    if (procs == NULL) {
        return 0;
    }
    if (sysctl(mib, 4, procs, &len, NULL, 0) != 0) {
        free(procs);
        return 0;
    }

    int count = (int)(len / sizeof(struct kinfo_proc));
    int found = 0;
    for (int i = 0; i < count; i++) {
        pid_t p = procs[i].kp_proc.p_pid;
        if (p <= 1 || procs[i].kp_proc.p_stat == SZOMB) {
            continue;
        }
        char ppath[PATH_MAX];
        if (fn((int)p, ppath, (uint32_t)sizeof(ppath)) <= 0) {
            continue;
        }
        char pcanon[PATH_MAX];
        const char *cmp = realpath(ppath, pcanon) ? pcanon : ppath;
        if (strcmp(cmp, canonical_exec) == 0) {
            if (out_pids != NULL && found < max_pids) {
                out_pids[found] = p;
            }
            found++;
        }
    }
    free(procs);
    return found;
}

static int wait_for_pid_count(const char *canonical_exec, int expected, int timeout_ms) {
    int elapsed = 0;
    int cur = 0;
    while (elapsed <= timeout_ms) {
        cur = list_matching_pids(canonical_exec, NULL, 0);
        if (cur == expected) {
            return cur;
        }
        usleep(50000);
        elapsed += 50;
    }
    return cur;
}

static void kill_all_matching(const char *canonical_exec) {
    pid_t pids[32];
    int n = list_matching_pids(canonical_exec, pids, 32);
    for (int i = 0; i < n; i++) {
        kill(pids[i], SIGTERM);
    }
    for (int step = 0; step < 30; step++) {
        while (waitpid(-1, NULL, WNOHANG) > 0) {
        }
        if (list_matching_pids(canonical_exec, NULL, 0) == 0) {
            return;
        }
        usleep(50000);
    }
    n = list_matching_pids(canonical_exec, pids, 32);
    for (int i = 0; i < n; i++) {
        kill(pids[i], SIGKILL);
    }
    for (int step = 0; step < 20; step++) {
        while (waitpid(-1, NULL, WNOHANG) > 0) {
        }
        if (list_matching_pids(canonical_exec, NULL, 0) == 0) {
            return;
        }
        usleep(50000);
    }
}

static int copy_file(const char *src, const char *dst) {
    int in_fd = open(src, O_RDONLY);
    if (in_fd < 0) {
        return -1;
    }
    int out_fd = open(dst, O_WRONLY | O_CREAT | O_TRUNC, 0755);
    if (out_fd < 0) {
        close(in_fd);
        return -1;
    }
    char buf[16384];
    ssize_t r;
    while ((r = read(in_fd, buf, sizeof(buf))) > 0) {
        ssize_t off = 0;
        while (off < r) {
            ssize_t w = write(out_fd, buf + off, (size_t)(r - off));
            if (w <= 0) {
                close(in_fd);
                close(out_fd);
                return -1;
            }
            off += w;
        }
    }
    close(in_fd);
    close(out_fd);
    return (r < 0) ? -1 : 0;
}

static int g_fails = 0;

static void check(const char *name, BOOL ok, const char *detail) {
    if (ok) {
        printf("CHECK %s: PASS\n", name);
    } else {
        printf("CHECK %s: FAIL\n", name);
        g_fails++;
    }
    if (detail != NULL && detail[0] != '\0') {
        fprintf(stderr, "INFO %s: %s\n", name, detail);
    }
    fflush(stdout);
    fflush(stderr);
}

int main(int argc, char **argv) {
    const char *prog = strrchr(argv[0], '/');
    prog = prog ? prog + 1 : argv[0];
    if (strcmp(prog, "NSWSLaunchTarget") == 0) {
        return run_helper_mode(argc, argv);
    }

    @autoreleasepool {
        char self_path[PATH_MAX];
        uint32_t sz = (uint32_t)sizeof(self_path);
        if (_NSGetExecutablePath(self_path, &sz) != 0) {
            fprintf(stderr, "ERROR: _NSGetExecutablePath failed\n");
            return 2;
        }
        char self_canon[PATH_MAX];
        if (realpath(self_path, self_canon) == NULL) {
            snprintf(self_canon, sizeof(self_canon), "%s", self_path);
        }

        char tmp_dir[PATH_MAX];
        snprintf(tmp_dir, sizeof(tmp_dir), "/tmp/eden-nsws-test-%d", (int)getpid());
        NSString *tmpDirStr = [NSString stringWithUTF8String:tmp_dir];
        NSString *appPath = [tmpDirStr stringByAppendingPathComponent:@"NSWSLaunchTarget.app"];
        NSString *contentsDir = [appPath stringByAppendingPathComponent:@"Contents"];
        NSString *macosDir = [contentsDir stringByAppendingPathComponent:@"MacOS"];
        NSString *execPath = [macosDir stringByAppendingPathComponent:@"NSWSLaunchTarget"];
        NSString *plistPath = [contentsDir stringByAppendingPathComponent:@"Info.plist"];
        NSString *logPath = [tmpDirStr stringByAppendingPathComponent:@"helper.log"];

        NSFileManager *fm = [NSFileManager defaultManager];
        [fm removeItemAtPath:tmpDirStr error:nil];
        NSError *dirErr = nil;
        if (![fm createDirectoryAtPath:macosDir
                withIntermediateDirectories:YES
                                 attributes:nil
                                      error:&dirErr]) {
            fprintf(stderr, "ERROR: failed to create bundle dir: %s\n",
                    [[dirErr localizedDescription] UTF8String]);
            return 2;
        }

        if (copy_file(self_canon, [execPath fileSystemRepresentation]) != 0) {
            fprintf(stderr, "ERROR: failed to copy helper binary\n");
            return 2;
        }
        chmod([execPath fileSystemRepresentation], 0755);

        NSString *plistXML =
            @"<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
            @"<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" "
            @"\"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n"
            @"<plist version=\"1.0\">\n"
            @"<dict>\n"
            @"  <key>CFBundleExecutable</key><string>NSWSLaunchTarget</string>\n"
            @"  <key>CFBundleIdentifier</key><string>org.edenos.test.nsws-launch-target</string>\n"
            @"  <key>CFBundleName</key><string>NSWSLaunchTarget</string>\n"
            @"  <key>CFBundlePackageType</key><string>APPL</string>\n"
            @"  <key>CFBundleShortVersionString</key><string>1.0</string>\n"
            @"  <key>CFBundleVersion</key><string>1</string>\n"
            @"  <key>LSUIElement</key><true/>\n"
            @"</dict>\n"
            @"</plist>\n";
        if (![plistXML writeToFile:plistPath
                        atomically:YES
                          encoding:NSUTF8StringEncoding
                             error:nil]) {
            fprintf(stderr, "ERROR: failed to write Info.plist\n");
            return 2;
        }

        if (access("/usr/bin/codesign", X_OK) == 0) {
            NSTask *cs = [[[NSTask alloc] init] autorelease];
            [cs setLaunchPath:@"/usr/bin/codesign"];
            [cs setArguments:[NSArray arrayWithObjects:@"--force", @"--sign", @"-", appPath, nil]];
            [cs setStandardOutput:[NSFileHandle fileHandleWithNullDevice]];
            [cs setStandardError:[NSFileHandle fileHandleWithNullDevice]];
            @try {
                [cs launch];
                [cs waitUntilExit];
            } @catch (NSException *ex) {
                (void)ex;
            }
        }

        char exec_canon[PATH_MAX];
        if (realpath([execPath fileSystemRepresentation], exec_canon) == NULL) {
            snprintf(exec_canon, sizeof(exec_canon), "%s", [execPath fileSystemRepresentation]);
        }

        NSURL *appURL = [NSURL fileURLWithPath:appPath];
        NSWorkspace *ws = [NSWorkspace sharedWorkspace];
        char detail[256];

        /* 1. Default NSWorkspaceOpenConfiguration properties */
        NSWorkspaceOpenConfiguration *defCfg = [NSWorkspaceOpenConfiguration configuration];
        BOOL cfgDefaultsOK = (defCfg != nil && defCfg.createsNewApplicationInstance == NO &&
                              defCfg.activates == YES);
        snprintf(detail, sizeof(detail), "createsNew=%d activates=%d",
                 (int)defCfg.createsNewApplicationInstance, (int)defCfg.activates);
        check("open_config_defaults", cfgDefaultsOK, detail);

        /* 2. First launch starts exactly 1 process */
        NSError *err1 = nil;
        NSRunningApplication *app1 = [ws launchApplicationAtURL:appURL
                                                        options:NSWorkspaceLaunchDefault
                                                  configuration:[NSDictionary dictionary]
                                                          error:&err1];
        if (app1 == nil && err1 != nil) {
            NSError *under = [[err1 userInfo] objectForKey:NSUnderlyingErrorKey];
            if (under != nil && [under code] == -10827 &&
                [fm fileExistsAtPath:@"/System/Applications/Calculator.app"]) {
                NSError *probeErr = nil;
                NSRunningApplication *probeApp =
                    [ws launchApplicationAtURL:
                            [NSURL fileURLWithPath:@"/System/Applications/Calculator.app"]
                                       options:NSWorkspaceLaunchWithoutActivation
                                 configuration:[NSDictionary dictionary]
                                         error:&probeErr];
                NSError *probeUnder = [[probeErr userInfo] objectForKey:NSUnderlyingErrorKey];
                if (probeApp == nil && probeUnder != nil && [probeUnder code] == -10827) {
                    [fm removeItemAtPath:tmpDirStr error:nil];
                    fprintf(stderr, "HOST_SANDBOX_LS_BLOCKED: macOS LaunchServices blocked by "
                                    "Seatbelt sandbox (kLSNoExecutableErr=-10827)\n");
                    return 77;
                }
                if (probeApp != nil) {
                    [probeApp terminate];
                }
            }
        }
        pid_t pid1 = (app1 != nil) ? [app1 processIdentifier] : -1;
        int cnt1 = wait_for_pid_count(exec_canon, 1, 3000);
        snprintf(detail, sizeof(detail), "pid1=%d count=%d err=%s", (int)pid1, cnt1,
                 err1 ? [[err1 localizedDescription] UTF8String] : "none");
        check("first_launch_starts_one", (app1 != nil && pid1 > 0 && err1 == nil && cnt1 == 1),
              detail);

        /* 3. Second default launchApplicationAtURL returns same PID and spawns no second copy */
        NSError *err2 = nil;
        NSRunningApplication *app2 = [ws launchApplicationAtURL:appURL
                                                        options:NSWorkspaceLaunchDefault
                                                  configuration:[NSDictionary dictionary]
                                                          error:&err2];
        pid_t pid2 = (app2 != nil) ? [app2 processIdentifier] : -1;
        usleep(300000);
        int cnt2 = list_matching_pids(exec_canon, NULL, 0);
        snprintf(detail, sizeof(detail), "pid1=%d pid2=%d count=%d err=%s", (int)pid1, (int)pid2,
                 cnt2, err2 ? [[err2 localizedDescription] UTF8String] : "none");
        check("second_launch_default_same_pid",
              (app2 != nil && pid2 == pid1 && err2 == nil && cnt2 == 1), detail);

        /* 4. launchApplication: (Beacon path) returns YES and keeps single instance */
        BOOL beaconOK = [ws launchApplication:appPath];
        usleep(300000);
        int cnt3 = list_matching_pids(exec_canon, NULL, 0);
        snprintf(detail, sizeof(detail), "ret=%d count=%d", (int)beaconOK, cnt3);
        check("launch_application_path_single_instance", (beaconOK && cnt3 == 1), detail);

        /* 5. openApplicationAtURL: with default configuration returns same PID */
        __block pid_t pidOpenDefault = -1;
        __block BOOL openDefaultErr = NO;
        dispatch_semaphore_t sem1 = dispatch_semaphore_create(0);
        NSWorkspaceOpenConfiguration *cfg1 = [NSWorkspaceOpenConfiguration configuration];
        [ws openApplicationAtURL:appURL
                   configuration:cfg1
               completionHandler:^(NSRunningApplication *app, NSError *error) {
                   pidOpenDefault = (app != nil) ? [app processIdentifier] : -1;
                   openDefaultErr = (error != nil);
                   dispatch_semaphore_signal(sem1);
               }];
        long wait1 = dispatch_semaphore_wait(
            sem1, dispatch_time(DISPATCH_TIME_NOW, (int64_t)10 * NSEC_PER_SEC));
        usleep(300000);
        int cnt4 = list_matching_pids(exec_canon, NULL, 0);
        snprintf(detail, sizeof(detail), "wait=%ld pid1=%d pidOpen=%d err=%d count=%d", wait1,
                 (int)pid1, (int)pidOpenDefault, (int)openDefaultErr, cnt4);
        check("open_config_default_same_pid",
              (wait1 == 0 && !openDefaultErr && pidOpenDefault == pid1 && cnt4 == 1), detail);

        /* 6. launchApplicationAtURL: with NSWorkspaceLaunchNewInstance spawns a second copy */
        NSError *errNew = nil;
        NSRunningApplication *appNew =
            [ws launchApplicationAtURL:appURL
                               options:(NSWorkspaceLaunchDefault | NSWorkspaceLaunchNewInstance)
                         configuration:[NSDictionary dictionary]
                                 error:&errNew];
        pid_t pidNew = (appNew != nil) ? [appNew processIdentifier] : -1;
        int cnt5 = wait_for_pid_count(exec_canon, 2, 3000);
        snprintf(detail, sizeof(detail), "pid1=%d pidNew=%d count=%d err=%s", (int)pid1,
                 (int)pidNew, cnt5, errNew ? [[errNew localizedDescription] UTF8String] : "none");
        check("launch_new_instance_spawns_second",
              (appNew != nil && pidNew > 0 && pidNew != pid1 && errNew == nil && cnt5 == 2),
              detail);

        /* 7. openApplicationAtURL: with createsNewApplicationInstance=YES spawns a third copy
              and forwards arguments */
        __block pid_t pidOpenNew = -1;
        __block BOOL openNewErr = NO;
        dispatch_semaphore_t sem2 = dispatch_semaphore_create(0);
        NSWorkspaceOpenConfiguration *cfg2 = [NSWorkspaceOpenConfiguration configuration];
        cfg2.createsNewApplicationInstance = YES;
        cfg2.arguments = [NSArray arrayWithObject:@"--eden-arg-token"];
        [ws openApplicationAtURL:appURL
                   configuration:cfg2
               completionHandler:^(NSRunningApplication *app, NSError *error) {
                   pidOpenNew = (app != nil) ? [app processIdentifier] : -1;
                   openNewErr = (error != nil);
                   dispatch_semaphore_signal(sem2);
               }];
        long wait2 = dispatch_semaphore_wait(
            sem2, dispatch_time(DISPATCH_TIME_NOW, (int64_t)10 * NSEC_PER_SEC));
        int cnt6 = wait_for_pid_count(exec_canon, 3, 3000);
        /* Wait briefly for helper to flush its log line */
        BOOL argForwarded = NO;
        for (int i = 0; i < 40 && !argForwarded; i++) {
            NSString *logText = [NSString stringWithContentsOfFile:logPath
                                                          encoding:NSUTF8StringEncoding
                                                             error:nil];
            NSString *needle = [NSString stringWithFormat:@"PID=%d", (int)pidOpenNew];
            if (logText != nil && [logText containsString:needle] &&
                [logText containsString:@"--eden-arg-token"]) {
                argForwarded = YES;
                break;
            }
            usleep(50000);
        }
        snprintf(detail, sizeof(detail),
                 "wait=%ld pid1=%d pidNew=%d pidOpenNew=%d err=%d count=%d arg=%d", wait2,
                 (int)pid1, (int)pidNew, (int)pidOpenNew, (int)openNewErr, cnt6, (int)argForwarded);
        check("open_config_new_instance_spawns_third_with_args",
              (wait2 == 0 && !openNewErr && pidOpenNew > 0 && pidOpenNew != pid1 &&
               pidOpenNew != pidNew && cnt6 == 3 && argForwarded),
              detail);

        /* 8. Cleanup all helper processes */
        kill_all_matching(exec_canon);
        int cntEnd = list_matching_pids(exec_canon, NULL, 0);
        [fm removeItemAtPath:tmpDirStr error:nil];
        snprintf(detail, sizeof(detail), "remaining=%d", cntEnd);
        check("cleanup_zero_leftover", (cntEnd == 0), detail);

        printf("SUMMARY: FAILS=%d\n", g_fails);
        fflush(stdout);
        return (g_fails == 0) ? 0 : 1;
    }
}
