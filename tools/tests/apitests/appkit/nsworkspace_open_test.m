/* SPDX-License-Identifier: MPL-2.0
 * Contributor name: OpenCode
 * Contributor email: opencode@edenos.local
 * Year: 2026
 * nsworkspace_open_test.m -- Host + EdenOS parity test for NSWorkspace opening:
 * openURL:, openFile: and openFile:withApplication: (issue #234).
 */
#import <AppKit/AppKit.h>
#import <Foundation/Foundation.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <mach-o/dyld.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int g_checks = 0;
static int g_fails = 0;

static void check(const char *name, BOOL ok, const char *detail) {
    g_checks++;
    if (!ok)
        g_fails++;
    printf("CHECK %s: %s\n", name, ok ? "PASS" : "FAIL");
    if (!ok && detail && detail[0])
        fprintf(stderr, "INFO %s: %s\n", name, detail);
    fflush(stdout);
}

static char *helper_tmp_dir(const char *argv0) {
    static char path[PATH_MAX];
    uint32_t sz = sizeof(path);
    if (_NSGetExecutablePath(path, &sz) != 0)
        snprintf(path, sizeof(path), "%s", argv0);
    char canon[PATH_MAX];
    const char *p = realpath(path, canon) ? canon : path;
    snprintf(path, sizeof(path), "%s", p);
    /* <tmp>/<Name>.app/Contents/MacOS/<Name> -> <tmp> */
    for (int i = 0; i < 4; i++) {
        char *slash = strrchr(path, '/');
        if (slash != NULL)
            *slash = '\0';
    }
    return path;
}

static int run_helper(const char *argv0) {
    char log_path[PATH_MAX];
    snprintf(log_path, sizeof(log_path), "%s/helper.log", helper_tmp_dir(argv0));
    int fd = open(log_path, O_WRONLY | O_CREAT | O_APPEND, 0644);
    if (fd >= 0) {
        char line[128];
        int n = snprintf(line, sizeof(line), "LAUNCH pid=%d\n", (int)getpid());
        ssize_t off = 0;
        while (off < n) {
            ssize_t w = write(fd, line + off, (size_t)(n - off));
            if (w <= 0)
                break;
            off += w;
        }
        close(fd);
    }
    return 0;
}

static int marker_count(NSString *logPath) {
    NSString *text = [NSString stringWithContentsOfFile:logPath
                                               encoding:NSUTF8StringEncoding
                                                  error:NULL];
    if (text == nil)
        return 0;
    int n = 0;
    for (NSString *line in [text componentsSeparatedByString:@"\n"]) {
        if ([line hasPrefix:@"LAUNCH "])
            n++;
    }
    return n;
}

static pid_t last_marker_pid(NSString *logPath) {
    NSString *text = [NSString stringWithContentsOfFile:logPath
                                               encoding:NSUTF8StringEncoding
                                                  error:NULL];
    if (text == nil)
        return -1;
    pid_t pid = -1;
    for (NSString *line in [text componentsSeparatedByString:@"\n"]) {
        if ([line hasPrefix:@"LAUNCH pid="])
            pid = (pid_t)atoi([[line substringFromIndex:11] UTF8String]);
    }
    return pid;
}

static BOOL wait_for_launch(NSString *logPath, int expected) {
    for (int i = 0; i < 150; i++) {
        if (marker_count(logPath) >= expected) {
            pid_t pid = last_marker_pid(logPath);
            for (int j = 0; j < 100 && pid > 0; j++) {
                if (kill(pid, 0) != 0 && errno == ESRCH)
                    break;
                usleep(20000);
            }
            return YES;
        }
        usleep(40000);
    }
    return NO;
}

static int copy_self(const char *dst) {
    char self[PATH_MAX];
    uint32_t sz = sizeof(self);
    if (_NSGetExecutablePath(self, &sz) != 0)
        return -1;
    int in_fd = open(self, O_RDONLY);
    if (in_fd < 0)
        return -1;
    int out_fd = open(dst, O_WRONLY | O_CREAT | O_TRUNC, 0755);
    if (out_fd < 0) {
        close(in_fd);
        return -1;
    }
    char buf[16384];
    ssize_t n;
    int ok = 0;
    while ((n = read(in_fd, buf, sizeof(buf))) > 0) {
        ssize_t off = 0;
        while (off < n) {
            ssize_t w = write(out_fd, buf + off, (size_t)(n - off));
            if (w <= 0) {
                ok = -1;
                break;
            }
            off += w;
        }
        if (ok != 0)
            break;
    }
    close(in_fd);
    close(out_fd);
    return n < 0 ? -1 : ok;
}

int main(int argc, char **argv) {
    (void)argc;
    const char *prog = strrchr(argv[0], '/');
    prog = prog ? prog + 1 : argv[0];
    if (strcmp(prog, "NSWSOpenTarget") == 0)
        return run_helper(argv[0]);

    @autoreleasepool {
        char tmp[PATH_MAX];
        snprintf(tmp, sizeof(tmp), "/tmp/eden-nsws-open-%d", (int)getpid());
        NSString *root = [NSString stringWithUTF8String:tmp];
        NSString *contents = [root stringByAppendingPathComponent:@"NSWSOpenTarget.app/Contents"];
        NSString *macos = [contents stringByAppendingPathComponent:@"MacOS"];
        NSString *execPath = [macos stringByAppendingPathComponent:@"NSWSOpenTarget"];
        NSString *plistPath = [contents stringByAppendingPathComponent:@"Info.plist"];
        NSString *appPath = [root stringByAppendingPathComponent:@"NSWSOpenTarget.app"];
        NSString *textPath = [root stringByAppendingPathComponent:@"sample.txt"];
        NSString *logPath = [root stringByAppendingPathComponent:@"helper.log"];
        NSFileManager *fm = [NSFileManager defaultManager];
        [fm removeItemAtPath:root error:nil];
        if (![fm createDirectoryAtPath:macos
                withIntermediateDirectories:YES
                                 attributes:nil
                                      error:NULL] ||
            copy_self([execPath fileSystemRepresentation]) != 0 ||
            ![@"sample text\n" writeToFile:textPath
                                atomically:YES
                                  encoding:NSUTF8StringEncoding
                                     error:NULL]) {
            fprintf(stderr, "ERROR: staging failed\n");
            return 2;
        }
        NSString *plist =
            @"<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
            @"<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" "
            @"\"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n"
            @"<plist version=\"1.0\"><dict>\n"
            @"<key>CFBundleExecutable</key><string>NSWSOpenTarget</string>\n"
            @"<key>CFBundleIdentifier</key><string>org.edenos.test.nsws-open-target</string>\n"
            @"<key>CFBundleName</key><string>NSWSOpenTarget</string>\n"
            @"<key>CFBundlePackageType</key><string>APPL</string>\n"
            @"<key>LSUIElement</key><true/>\n"
            @"</dict></plist>\n";
        [plist writeToFile:plistPath atomically:YES encoding:NSUTF8StringEncoding error:NULL];
        if (access("/usr/bin/codesign", X_OK) == 0) {
            NSTask *cs = [[NSTask alloc] init];
            cs.launchPath = @"/usr/bin/codesign";
            cs.arguments = @[ @"--force", @"--sign", @"-", appPath ];
            cs.standardOutput = [NSFileHandle fileHandleWithNullDevice];
            cs.standardError = [NSFileHandle fileHandleWithNullDevice];
            @try {
                [cs launch];
                [cs waitUntilExit];
            } @catch (id ex) {
                (void)ex;
            }
        }

        NSWorkspace *ws = [NSWorkspace sharedWorkspace];
        NSURL *appURL = [NSURL fileURLWithPath:appPath];
        char detail[256] = {0};

        /* Invalid inputs must return NO without raising an exception. */
        NSURL *nilURL = nil;
        NSString *nilPath = nil;
        BOOL noRaise = YES;
        BOOL ret = NO;
        @try {
            ret = [ws openURL:nilURL] || [ws openURL:[NSURL URLWithString:@"zzzzunknown://x"]] ||
                  [ws openURL:[NSURL fileURLWithPath:@"/tmp/does-not-exist-nsws"]];
        } @catch (NSException *e) {
            noRaise = NO;
            snprintf(detail, sizeof(detail), "%s: %s", [[e name] UTF8String],
                     [[e reason] UTF8String]);
        }
        check("open_url_invalid_no_raise", noRaise && !ret, detail);

        ret = YES;
        @try {
            ret = [ws openFile:@"/tmp/does-not-exist-nsws"] || [ws openFile:@""] ||
                  [ws openFile:nilPath];
        } @catch (NSException *e) {
            noRaise = NO;
            snprintf(detail, sizeof(detail), "%s", [[e reason] UTF8String]);
        }
        check("open_file_invalid_no_raise", noRaise && !ret, detail);

        ret = YES;
        @try {
            ret = [ws openFile:@"/tmp/does-not-exist-nsws"
                      withApplication:@"/tmp/no-such-app-nsws.app"] ||
                  [ws openFile:textPath withApplication:@"/tmp/no-such-app-nsws.app"];
        } @catch (NSException *e) {
            noRaise = NO;
            snprintf(detail, sizeof(detail), "%s", [[e reason] UTF8String]);
        }
        check("open_file_app_invalid_no_raise", noRaise && !ret, detail);

        BOOL ok = NO;
        ret = NO;
        @try {
            ret = [ws openURL:appURL];
        } @catch (NSException *e) {
            snprintf(detail, sizeof(detail), "%s: %s", [[e name] UTF8String],
                     [[e reason] UTF8String]);
        }
        ok = ret && wait_for_launch(logPath, 1);
        check("open_url_launches_app", ok, detail);

        detail[0] = '\0';
        ret = NO;
        @try {
            ret = [ws openFile:appPath];
        } @catch (NSException *e) {
            snprintf(detail, sizeof(detail), "%s: %s", [[e name] UTF8String],
                     [[e reason] UTF8String]);
        }
        ok = ret && wait_for_launch(logPath, 2);
        check("open_file_launches_app", ok, detail);

        detail[0] = '\0';
        ret = NO;
        @try {
            ret = [ws openFile:textPath withApplication:appPath];
        } @catch (NSException *e) {
            snprintf(detail, sizeof(detail), "%s: %s", [[e name] UTF8String],
                     [[e reason] UTF8String]);
        }
        ok = ret && wait_for_launch(logPath, 3);
        check("open_file_with_app_launches", ok, detail);

        [fm removeItemAtPath:root error:nil];
        printf("CHECKS=%d\nFAILS=%d\nAPPKIT-NSWORKSPACE-OPEN-PROBE-DONE\n", g_checks, g_fails);
        fflush(stdout);
        return g_fails == 0 ? 0 : 1;
    }
}
