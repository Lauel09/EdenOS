/*
 * Copyright (C) 2022-2025 Zoe Knox <zoe@pixin.net>
 * 
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
 * THE SOFTWARE.
 */

#import <unistd.h>
#import "common.h"
#import "WindowServer.h"
#import <sys/event.h>
#import <termios.h>
#import <sys/ioctl.h>
#import <sys/vtty.h>
#import <sys/consio.h>
#import <servers/bootstrap.h>
#import "message.h"

#define FINISH(x) ret=(x); goto __finish;

/* A14 temporary bring-up trace: stderr, unbuffered, independent of NSLog's
 * formatting path so a crash inside NSLog is still visible on the console. */
#include "a14trace.h"
#include "wsrawlog.h"

#include <signal.h>
#include <sys/ucontext.h>
#include <mach-o/dyld.h>
#include <dlfcn.h>

/* A14 bring-up: a signal is the only surviving evidence when the crash is
 * inside a shared library; a14crash.h prints registers, the selector and a
 * frame-pointer backtrace resolved to image+offset. */
#include "a14crash.h"

static void a14_crash_handler(int sig, siginfo_t *info, void *ctx)
{
    a14crash_dump(sig, info, ctx, "A14WS CRASH");
}

static void a14_install_crash_handler(void)
{
    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_sigaction = a14_crash_handler;
    sa.sa_flags = SA_SIGINFO;
    sigaction(SIGSEGV, &sa, NULL);
    sigaction(SIGBUS, &sa, NULL);
    sigaction(SIGILL, &sa, NULL);
    sigaction(SIGABRT, &sa, NULL);
    sigaction(SIGTRAP, &sa, NULL);
}

extern int optopt;
static jmp_buf jb;

/* A14 bring-up: proves dyld reached this image's initializers even if a
 * later startup step crashes before main. */
__attribute__((constructor)) static void a14_premain_trace(void) {
    A14TRACE("A14WS M0 pre-main");
}

void *machSvcLoop(void *arg) {
    WindowServer *ws = (__bridge WindowServer *)arg;
    /* Apple's MIG servers receive into a long-lived buffer allocated once,
     * never a 128 KiB stack local on a 512 KiB secondary pthread stack. */
    ReceiveMessage *recv = calloc(1, sizeof(ReceiveMessage));
    while(1) {
        @autoreleasepool {
            [ws receiveMachMessage:recv];
        }
    }
    free(recv);
    return NULL;
}

void *kqSvcLoop(void *arg) {
    WindowServer *ws = (__bridge WindowServer *)arg;
    while(1) {
        @autoreleasepool {
            [ws processKernelQueue];
        }
    }
    return NULL;
}

static void crashHandler(int sig) {
    longjmp(jb, SIGSEGV);
}

int main(int argc, const char *argv[]) {
    A14TRACE("A14WS M1 main enter");
    A14TRACE("A14WS IMAGE slide=%ld", (long)_dyld_get_image_vmaddr_slide(0));
    a14_install_crash_handler();
    NSAutoreleasePool *pool = [NSAutoreleasePool new];
    int logLevel = WS_ERROR;
    srandomdev();
    int curShell = LOADING;
    WindowServer *ws = nil;
    [pool drain];
    A14TRACE("A14WS M2 pool drained");

    /* Become immortal. Mwahahahaha! 
     * Note: don't trap SIGCHLD - we need it to wait on process exits
     */
    signal(SIGHUP, SIG_IGN);
    signal(SIGINT, SIG_IGN);
    signal(SIGQUIT, SIG_IGN);
    signal(SIGPIPE, SIG_IGN);
    signal(SIGALRM, SIG_IGN);
    signal(SIGTTIN, SIG_IGN);
    signal(SIGTTOU, SIG_IGN);
    signal(SIGTSTP, SIG_IGN);
    signal(SIGUSR1, SIG_IGN);
    signal(SIGUSR2, SIG_IGN);
#ifdef SIGTHR
    signal(SIGTHR, SIG_IGN);
#endif
#ifdef SIGLIBRT
    signal(SIGLIBRT, SIG_IGN);
#endif

    /* Drop our controlling terminal - we're gonna switch */
    /* This is the recommended but sucky way. Using TIOCNOTTY isn't working */
    /* When launchd started us (parent is pid 1) we have no controlling
     * terminal to shed, and forking would orphan the child from launchd's job:
     * bootstrap_check_in() is only honoured for the job's own process. */
    if(getppid() != 1) {
        pid_t pid = fork();
        int status;
        switch(pid) {
            case -1: NSLog(@"fork: %s", strerror(errno)); exit(1);
            case 0: break; // let child continue
            default: NSLog(@"parent: waiting"); waitpid(pid, &status, 0); exit(status); // parent
        }
    }

    setsid(); // Start a new session (EPERM if launchd already made us a leader)
    A14TRACE("A14WS M3 after setsid");

    int ret = 0;
    int vt = 0, origvt = 0;
    int fd = open("/dev/vtty0", O_RDWR|O_CLOEXEC);
    A14TRACE("A14WS M4 open /dev/vtty0 fd=%d errno=%d", fd, errno);
    if(fd < 0) {
        NSLog(@"Cannot open console: %s", strerror(errno));
        FINISH(1);
    }

    ioctl(fd, VT_GETACTIVE, &origvt);
    A14TRACE("A14WS M5 VT_GETACTIVE orig=%d", origvt);

    if(ioctl(fd, VT_OPENQRY, &vt) < 0) {
        NSLog(@"Cannot allocate terminal: %s", strerror(errno));
        FINISH(1);
    }
    A14TRACE("A14WS M6 VT_OPENQRY vt=%d", vt);

    char filename[64];
    sprintf(filename, "/dev/vtty%d", vt - 1);
    A14TRACE("M6b about to NSLog Allocated vt");
    A14TRACE("Allocated vt %d (%s)", vt, filename);
    A14TRACE("M6c after Allocated vt NSLog");

    int wsfd = open(filename, O_RDWR|O_CLOEXEC);
    A14TRACE("A14WS M7 open %s fd=%d errno=%d", filename, wsfd, errno);
    if(wsfd < 0) {
        NSLog(@"Cannot open terminal: %s", strerror(errno));
        FINISH(1);
    }

    struct vt_mode mode = {
        .mode = VT_PROCESS,
        .frsig = SIGUSR1,
        .acqsig = SIGUSR1,
        .relsig = SIGUSR2
    };

    if(setjmp(jb) != 0)
        goto __finish; // sighandler must have caught something - get out
    //signal(SIGSEGV, crashHandler);

    if(ioctl(wsfd, VT_ACTIVATE, vt) < 0) {
        NSLog(@"Cannot activate terminal: %s", strerror(errno));
        FINISH(1);
    }
    A14TRACE("A14WS M8 VT_ACTIVATE ok");

    /* Apple's WindowServer never steals the text console's controlling
     * terminal: launchd has already made us a session leader with a ctty, so
     * TIOCSCTTY here only fails with EPERM and spams the console.  Do not
     * make the call on ravynOS. */
    if(ioctl(wsfd, VT_SETMODE, &mode) < 0)
        NSLog(@"Cannot lock VT switching: %s", strerror(errno));

    // Turn off tty input echo
    struct termios old, new;
    tcgetattr(wsfd, &old);
    new = old;
    new.c_lflag &= ~(ICANON | ECHO);
    tcsetattr(wsfd,TCSANOW, &new);
    A14TRACE("A14WS M9 after termios");

    /* CONS_MOUSECTL is a FreeBSD syscons ioctl that macOS does not have;
     * Apple's WindowServer does not hide a text-console cursor at all.  The
     * framebuffer cursor is drawn by -[WindowServer run] instead. */

    ws = [WindowServer new];
    A14TRACE("A14WS M10 WindowServer new -> %p", (__bridge void *)ws);
    if(ws == nil)
        exit(1);

    int opt;
    while((opt = getopt(argc, argv, "LxvD:")) != -1) {
        switch(opt) {
            case 'L': // bypass loginwindow, run desktop for current user
                curShell = DESKTOP;
                break;
            case 'x': // just run the compositor
                curShell = NONE;
                break;
            case 'v':
                logLevel++;
                break;
            case 'D':
                if(optarg != NULL) {
                    if(optarg[1] != '=') break;
                    int level = MAX(0, optarg[2] - '0');
                    level = MIN(level, WS_INFO);
                    [ws setDebugLevel:level subsystem:optarg[0]];
                }
                break;
        }
    }
    [ws setLogLevel:logLevel];

    pthread_t machSvcThread;
    if([ws servicePort] != MACH_PORT_NULL)
        pthread_create(&machSvcThread, NULL, machSvcLoop, (__bridge void *)ws);
    else
        A14TRACE("A14WS M10b no service port: Mach service loop not started");

    pthread_t kqThread;
    pthread_create(&kqThread, NULL, kqSvcLoop, (__bridge void *)ws);

    [ws setShell:curShell];
    A14TRACE("A14WS M11 entering run shell=%d", curShell);
    [ws run];
    A14TRACE("A14WS M12 run returned");
    ws = nil;

__finish:
    // Restore old terminal settings
    tcsetattr(wsfd, TCSANOW, &old);

    // Go back to the original vt now!
    if(ioctl(fd, VT_ACTIVATE, origvt) < 0)
        NSLog(@"Cannot restore original VT %d: %s", origvt, strerror(errno));
    else
        NSLog(@"Reactivated VT %d", origvt);

    memset(&mode, 0, sizeof(mode));
    if(ioctl(wsfd, VT_SETMODE, &mode) < 0)
        NSLog(@"Cannot release VT switching: %s", strerror(errno));

    close(fd);
    close(wsfd);
    pthread_cancel(machSvcThread);
    pthread_cancel(kqThread);
    exit(0);
}

