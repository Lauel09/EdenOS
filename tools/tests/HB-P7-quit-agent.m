/* SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * HB-P7-quit-agent.m -- AppKit GUI test application for the HB-P7 quit flow.
 *
 * Modes:
 *   cancel            applicationShouldTerminate: returns NSTerminateCancel
 *                     (optionally after --delay-ms before replying).
 *   later-yes         returns NSTerminateLater, then calls
 *                     replyToApplicationShouldTerminate:YES after --delay-ms.
 *   later-no          returns NSTerminateLater, then calls
 *                     replyToApplicationShouldTerminate:NO after --delay-ms.
 *   spawn-child       after NSApplication init, fork+exec /bin/sleep and
 *                     write app/child pids to --result.
 *   preserve-handler  set a custom SIGTERM handler before creating NSApp and
 *                     verify it is not replaced; delegate cancels.
 */
#import <AppKit/NSApplication.h>
#import <Foundation/Foundation.h>

#include <fcntl.h>
#include <limits.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static NSString *gMode = nil;
static NSString *gResultPath = nil;
static NSString *gReadyPath = nil;
static long gDelayMs = 500;
static BOOL gLaterScheduled = NO;
static volatile sig_atomic_t gCustomTermSeen = 0;
static int gCustomTermFd = -1;

static void p7_append_result(const char *line) {
    if (gResultPath == nil)
        return;
    int fd = open([gResultPath fileSystemRepresentation], O_WRONLY | O_CREAT | O_APPEND, 0644);
    if (fd < 0)
        return;
    size_t len = strlen(line);
    ssize_t off = 0;
    while ((size_t)off < len) {
        ssize_t n = write(fd, line + off, len - (size_t)off);
        if (n <= 0)
            break;
        off += n;
    }
    close(fd);
}

static void p7_write_ready(void) {
    if (gReadyPath == nil)
        return;
    FILE *f = fopen([gReadyPath fileSystemRepresentation], "w");
    if (!f)
        return;
    fprintf(f, "pid=%d uid=%u\n", (int)getpid(), (unsigned)getuid());
    fclose(f);
}

static void p7_custom_term_handler(int sig) {
    (void)sig;
    gCustomTermSeen = 1;
    if (gCustomTermFd >= 0) {
        const char msg[] = "CUSTOM-SIGTERM\n";
        (void)write(gCustomTermFd, msg, sizeof(msg) - 1);
    }
}

@interface P7QuitDelegate : NSObject <NSApplicationDelegate>
- (void)p7LaterReply;
@end

@implementation P7QuitDelegate

- (NSApplicationTerminateReply)applicationShouldTerminate:(NSApplication *)sender {
    (void)sender;
    if ([gMode isEqualToString:@"cancel"] || [gMode isEqualToString:@"preserve-handler"]) {
        p7_append_result("CANCEL-REQUESTED\n");
        if (gDelayMs > 0 && [gMode isEqualToString:@"cancel"])
            usleep((useconds_t)(gDelayMs * 1000));
        p7_append_result("CANCEL-REPLIED\n");
        return NSTerminateCancel;
    }
    if ([gMode isEqualToString:@"later-yes"] || [gMode isEqualToString:@"later-no"]) {
        if (!gLaterScheduled) {
            gLaterScheduled = YES;
            p7_append_result("LATER-REQUESTED\n");
            double delay = (gDelayMs > 0) ? ((double)gDelayMs / 1000.0) : 0.5;
            [self performSelector:@selector(p7LaterReply) withObject:nil afterDelay:delay];
        }
        return NSTerminateLater;
    }
    if ([gMode isEqualToString:@"now"])
        return NSTerminateNow;
    return NSTerminateCancel;
}

- (void)p7LaterReply {
    if ([gMode isEqualToString:@"later-yes"]) {
        p7_append_result("LATER-YES-REPLY\n");
        [NSApp replyToApplicationShouldTerminate:YES];
    } else {
        p7_append_result("LATER-NO-REPLY\n");
        [NSApp replyToApplicationShouldTerminate:NO];
        gLaterScheduled = NO;
    }
}

@end

int main(int argc, char **argv) {
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--mode") == 0 && i + 1 < argc) {
            gMode = [NSString stringWithUTF8String:argv[++i]];
        } else if (strcmp(argv[i], "--result") == 0 && i + 1 < argc) {
            gResultPath = [NSString stringWithUTF8String:argv[++i]];
        } else if (strcmp(argv[i], "--ready") == 0 && i + 1 < argc) {
            gReadyPath = [NSString stringWithUTF8String:argv[++i]];
        } else if (strcmp(argv[i], "--delay-ms") == 0 && i + 1 < argc) {
            gDelayMs = strtol(argv[++i], NULL, 10);
        }
    }
    if (gMode == nil)
        return 2;

    if ([gMode isEqualToString:@"preserve-handler"]) {
        if (gResultPath != nil)
            gCustomTermFd = open([gResultPath fileSystemRepresentation],
                                 O_WRONLY | O_CREAT | O_APPEND, 0644);
        struct sigaction act;
        memset(&act, 0, sizeof(act));
        act.sa_handler = p7_custom_term_handler;
        sigemptyset(&act.sa_mask);
        (void)sigaction(SIGTERM, &act, NULL);
    }

    @autoreleasepool {
        NSApplication *app = [NSApplication sharedApplication];
        P7QuitDelegate *delegate = [[P7QuitDelegate alloc] init];
        [app setDelegate:delegate];
        p7_write_ready();

        if ([gMode isEqualToString:@"spawn-child"]) {
            signal(SIGCHLD, SIG_IGN);
            pid_t child = fork();
            if (child == 0) {
                char *child_argv[] = {(char *)"sleep", (char *)"300", NULL};
                execv("/bin/sleep", child_argv);
                _exit(127);
            }
            if (gResultPath != nil) {
                FILE *f = fopen([gResultPath fileSystemRepresentation], "w");
                if (f) {
                    fprintf(f, "app=%d child=%d\n", (int)getpid(), (int)child);
                    fclose(f);
                }
            }
        }
        [app run];
    }
    return 0;
}
