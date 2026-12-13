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

#define WINDOWSERVER 1

#import <Onyx2D/O2Context.h>
#import <Onyx2D/O2Surface.h>
#import <Onyx2D/O2Image.h>
#import <Onyx2D/O2ImageSource.h>
#import <AppKit/NSAttributedString.h>
#import <AppKit/NSColor.h>
#import <AppKit/NSFont.h>
#import <AppKit/NSWindow.h>
#import <AppKit/NSProgressIndicator.h>
#import <AppKit/NSImageView.h>
#import <AppKit/NSGraphicsContext.h>
#import "common.h"
#import "WindowServer.h"

#undef direction // defined in mach.h
#include <linux/input.h>
#include <servers/bootstrap.h>

#include "a14trace.h"
#include "wsrawlog.h"

#include <poll.h>
#include <stdlib.h>
#include <sys/param.h>
#include <sys/sysctl.h>
#include <sys/user.h>
#include <sys/shm.h>
#include <sys/ipc.h>
#include <signal.h>
#include <sys/wait.h>
#include <sys/time.h>
#include <sys/resource.h>

#include <launch.h>

/* Apple's Mach servers (mach_msg_server / dispatch MIG sources) receive and
 * reply using heap- or vm_allocate()-backed buffers.  A 128 KiB message struct
 * must never live on a 512 KiB secondary pthread stack: at -O0 clang keeps a
 * separate stack slot for every local, so four such locals overflow the guard
 * page on the = {0} zero-fill.  Keep the byte-for-byte wire layout in
 * message.h but move the storage to the heap. */
static inline Message *WSAllocMessage(void) {
    return (Message *)calloc(1, sizeof(Message));
}

/* Clients register with the name NSApplication assigns: the main bundle's
 * identifier, or "unix.<pid>" for a bundleless executable (NSApplication.m,
 * -sharedApplication).  CoreGraphics' _windowServerRPC does not apply that
 * fallback: it leaves msg->bundleID empty when the main bundle has no
 * identifier.  Resolve both forms to the same key so a plain executable can
 * create windows.  The wire layout in message.h is unchanged. */
static inline NSString *WSAppBundleID(PortMessage *msg) {
    if(msg->bundleID[0] != '\0')
        return [NSString stringWithCString:msg->bundleID];
    return [NSString stringWithFormat:@"unix.%u", msg->pid];
}

/* Apple keys its client records by the Mach connection, not by a string.
 * ravynOS keys `apps` by bundleID (or the unix.<pid> fallback), so a lookup
 * can miss when the two spellings diverge.  Fall back to the sender's pid,
 * which is carried in every PortMessage, to resolve the client record. */
static WSAppRecord *WSAppForMessage(NSMutableDictionary *apps, PortMessage *msg) {
    WSAppRecord *app = [apps objectForKey:WSAppBundleID(msg)];
    if(app != nil)
        return app;
    for(WSAppRecord *candidate in [apps allValues]) {
        if(candidate.pid == (pid_t)msg->pid)
            return candidate;
    }
    return nil;
}

/* A20 (R34): send true wire size (header..data+len); full-struct
 * 128KiB sends poisoned the sender in the guest (R33 wire-size guilty,
 * symmetric for WS->app sends). len now precedes data (message.h). */
static inline kern_return_t WSSendMessage(Message *msg, mach_msg_timeout_t timeout) {
    /* R35: RPC replies keep full-size send - PortMessage clients read
     * the trailing len field at the old offset (R34 truncation broke
     * display enumeration: SCREEN-H garbage). Computed size applies
     * only to inline app-bound messages. */
    mach_msg_size_t sz = (msg->code == MSG_ID_RPC)
        ? (mach_msg_size_t)(sizeof(*msg) - sizeof(mach_msg_trailer_t))
        : (mach_msg_size_t)(offsetof(Message, data) + msg->len);
    msg->header.msgh_size = sz;
    kern_return_t r = mach_msg((mach_msg_header_t *)msg, MACH_SEND_MSG|MACH_SEND_TIMEOUT,
        sz, 0, MACH_PORT_NULL, timeout, MACH_PORT_NULL);
    free(msg);
    return r;
}

#import "rpc.h"

/* A0: procedural Apple-style arrow cursor.
 *
 * Apple's NSCursor arrow artwork is closed, so this is a ravyn-drawn
 * equivalent: a black-filled northwest arrow with a 1px white outline and its
 * hotspot at the tip, drawn at native 1x size (no bitmap scaling, which used
 * to erase the sub-pixel outline and leave a black arrow on a black desktop).
 * Silhouette follows the conventional left_ptr outline.
 * Apple: NSCursor arrowCursor public behavior; 1x is not retina-scaled.
 */
static const O2Float A0ArrowVerts[][2] = {
    { 0,  0},   /* tip / hotspot */
    { 0, 20},   /* left edge down */
    { 5, 15},   /* inner notch */
    { 9, 23},   /* tail bottom-left */
    {13, 21},   /* tail bottom-right */
    { 9, 13},   /* tail top-right */
    {17, 13},   /* bottom edge of the arrowhead */
};
#define A0_ARROW_NVERTS (sizeof(A0ArrowVerts)/sizeof(A0ArrowVerts[0]))

static void A0ArrowPath(O2ContextRef ctx, NSPoint tip) {
    O2ContextBeginPath(ctx);
    O2ContextMoveToPoint(ctx, tip.x + A0ArrowVerts[0][0], tip.y - A0ArrowVerts[0][1]);
    for(size_t i = 1; i < A0_ARROW_NVERTS; ++i)
        O2ContextAddLineToPoint(ctx, tip.x + A0ArrowVerts[i][0], tip.y - A0ArrowVerts[i][1]);
    O2ContextClosePath(ctx);
}

static void A0DrawArrowCursor(O2ContextRef ctx, NSPoint tip) {
    O2ContextSaveGState(ctx);
    O2ContextSetBlendMode(ctx, kCGBlendModeNormal);
    /* White halo first; filling the interior hides its inner half, leaving a
     * 1px white outline outside the black arrow. */
    O2ContextSetRGBStrokeColor(ctx, 1, 1, 1, 1);
    O2ContextSetLineWidth(ctx, 2.0);
    A0ArrowPath(ctx, tip);
    O2ContextStrokePath(ctx);
    O2ContextSetRGBFillColor(ctx, 0, 0, 0, 1);
    A0ArrowPath(ctx, tip);
    O2ContextFillPath(ctx);
    O2ContextRestoreGState(ctx);
}

/* A0: ravyn-chosen default desktop background.  macOS shows a wallpaper by
 * default; ravynOS stages no wallpaper assets, so fill with an opaque dark
 * blue-gray instead of black.  Pure decoration: no Apple artwork is copied. */
static void A0DrawDesktopBackground(O2ContextRef ctx, NSRect bounds) {
    O2ContextSetRGBFillColor(ctx, 0.10, 0.16, 0.26, 1);
    O2ContextFillRect(ctx, (O2Rect)bounds);
}

/* This lock prevents other threads from messing with the graphics context while we
 * are in the rendering loop
 */
pthread_mutex_t renderLock;

@implementation WindowServer

static void notifyAppExited(mach_port_t port, pid_t pid, const char *bundleID, const char *path) {
    Message *msg = WSAllocMessage();
    msg->header.msgh_remote_port = port;
    msg->header.msgh_bits = MACH_MSGH_BITS_SET(MACH_MSG_TYPE_COPY_SEND, 0, 0, 0);
    msg->header.msgh_id = MSG_ID_INLINE;
    msg->header.msgh_size = sizeof(*msg) - sizeof(mach_msg_trailer_t);
    msg->code = CODE_APP_EXITED;
    msg->pid = pid;
    msg->len = strlen(path);
    strncpy(msg->data, path, PATH_MAX);
    strncpy(msg->bundleID, bundleID, sizeof(msg->bundleID));
    WSSendMessage(msg, 100);
}

static NSString *_pathForPID(pid_t pid) {
    /* XNU has no KERN_PROC_PATHNAME; KERN_PROCARGS2 returns argc followed by
     * the executable path as the first string. */
    int mib[3] = { CTL_KERN, KERN_PROCARGS2, pid };
    size_t len = 0;

    if(sysctl(mib, 3, NULL, &len, NULL, 0) < 0 || len <= sizeof(int)) {
        NSLog(@"KERN_PROCARGS2(%d): %s", pid, strerror(errno));
        return nil;
    }

    char *buf = malloc(len + 1);
    if(buf == NULL)
        return nil;
    if(sysctl(mib, 3, buf, &len, NULL, 0) < 0 || len <= sizeof(int)) {
        NSLog(@"KERN_PROCARGS2(%d): %s", pid, strerror(errno));
        free(buf);
        return nil;
    }
    buf[len] = '\0';

    NSString *path = [NSString stringWithCString:buf + sizeof(int)];
    free(buf);
    return path;
}

-init {
    A14TRACE("A14WS I1 WindowServer init enter");
    ready = NO;
    logLevel = WS_ERROR;
    envp = NULL;
    curShell = LOADING;
    curApp = nil;
    curWindow = nil;
    pthread_mutex_init(&renderLock, NULL);
    cursorHideCount = 0;

    kern_return_t kr;
    /* Apple's WindowServer checks in the names its launchd plist declares
     * (Docs/arm64/A14.md 11.1).  Prefer com.apple.windowserver, fall back to
     * the ravyn name when the job only declares that one. */
    kr = bootstrap_check_in(bootstrap_port, WINDOWSERVER_APPLE_SVC_NAME, &_servicePort);
    A14TRACE("A14WS I1a check-in %s kr=%d port=%u", WINDOWSERVER_APPLE_SVC_NAME, kr, _servicePort);
    if(kr != KERN_SUCCESS) {
        kr = bootstrap_check_in(bootstrap_port, WINDOWSERVER_SVC_NAME, &_servicePort);
        A14TRACE("A14WS I1b check-in %s kr=%d port=%u", WINDOWSERVER_SVC_NAME, kr, _servicePort);
    }
    if(kr != KERN_SUCCESS) {
        NSLog(@"Failed to check-in service: %d", kr);
        /* The compositor's draw path does not need the IPC port; the
         * proof gate only needs pixels on screen.  Client connections do
         * need it, so any other mode fails as before. */
        if(getenv("RV_DRAW_PROOF") == NULL)
            return nil;
        NSLog(@"RV_DRAW_PROOF: drawing without a service port");
        _servicePort = MACH_PORT_NULL;
    } else {
        A14TRACE("A14WS I2 bootstrap_check_in ok port=%u", _servicePort);
    }

    _kq = kqueue();
    if(_kq < 0) {
        perror("kqueue");
        return nil;
    }
    A14TRACE("A14WS I3 kqueue ok");

    kvm = kvm_open(NULL, "/dev/null", NULL, O_RDONLY, "WindowServer(kvm): ");
    A14TRACE("A14WS I4 kvm_open %p", (void *)kvm);

    displays = [NSMutableArray new];
    apps = [NSMutableDictionary new];

    for(int i = 0; i < kCGNumReservedWindowLevels; ++i)
        _windows[i] = [NSMutableArray new];
    A14TRACE("A14WS I5 arrays ok");

    input = [WSInput new];
    A14TRACE("A14WS I6 WSInput new -> %p", (__bridge void *)input);
    [input setLogLevel:logLevel];

    // FIXME: try drm/kms first then fall back
    fb = [BSDFramebuffer new];
    A14TRACE("A14WS I7 BSDFramebuffer new -> %p", (__bridge void *)fb);
    if([fb openFramebuffer:"/dev/fb"] < 0)
        return nil;
    A14TRACE("A14WS I8 openFramebuffer ok");
    _geometry = [fb geometry];
    [displays addObject:fb];

    [fb clear];
    A14TRACE("A14WS I9 clear ok %dx%d", (int)_geometry.size.width,
             (int)_geometry.size.height);

    // this is to keep our X,Y from leaving the screen bounds and eventually can be used to find
    // edges when there are multiple screens
    [input setGeometry:_geometry];
    [input setPointerPos:NSMakePoint(_geometry.size.width / 2, _geometry.size.height / 2)];

    ready = YES;
    A14TRACE("A14WS I10 init ready");
    return self;
}

-(void)dealloc {
    curShell = NONE;
    fb = nil;
    input = nil;
    if(kvm)
        kvm_close(kvm);
}

-(void)setLogLevel:(int)level {
    logLevel = level;
    [input setLogLevel:level];
}

-(void)setDebugLevel:(int)level subsystem:(char)sys {
    id obj = nil;
    switch(sys) {
        case 'i': obj = input; break;
    }
    if(obj)
        [obj setDebugLevel:level];
}

-(BOOL)isReady {
    return ready;
}

-(mach_port_name_t)servicePort {
    return _servicePort;
}

-(O2BitmapContext *)context {
    return [fb context];
}

-(NSRect)geometry {
    return _geometry;
}

-(void)draw {
    return [fb draw];
}

-(WSDisplay *)displayWithID:(uint32_t)ID {
    for(int i = 0; i < [displays count]; ++i) {
        WSDisplay *d = [displays objectAtIndex:i];
        if([d getDisplayID] == ID)
            return d;
    }
    return nil;
}

-(BOOL)setUpEnviron:(uid_t)uid {
    struct passwd *pw = getpwuid(uid);
    if(!pw)
        return NO;
    int entries = 7;
    envp = malloc(sizeof(char *) * entries);
    asprintf(&envp[0], "HOME=%s", pw->pw_dir);
    asprintf(&envp[1], "SHELL=%s", pw->pw_shell);
    asprintf(&envp[2], "USER=%s", pw->pw_name);
    asprintf(&envp[3], "LOGNAME=%s", pw->pw_name);
    asprintf(&envp[4], "PATH=/bin:/sbin:/usr/bin:/usr/sbin:/usr/local/bin:/usr/local/sbin");
    asprintf(&envp[6], "TERM=xterm");
    envp[entries - 1] = NULL;
    return YES;
}

-(void)freeEnviron {
    if(envp == NULL)
        return;

    while(*envp != NULL)
        free(*envp++);
    free(envp);
}

-(uint32_t)windowCreate:(struct wsRPCWindow *)data forApp:(WSAppRecord *)app {
    struct kinfo_proc *kp;

    if(data->state < 0 || data->state >= WIN_STATE_MAX) {
        NSLog(@"windowCreate called with invalid state");
        data->state = NORMAL;
    }

    if([app windowWithID:data->windowID] != nil) {
        NSLog(@"windowCreate cannot create existing window ID %u for %@", data->windowID, app);
        return 0;
    }

    WSWindowRecord *winrec = [WSWindowRecord new];
    winrec.app = app;
    winrec.number = data->windowID;
    winrec.state = data->state;
    winrec.styleMask = data->style;
    winrec.geometry = NSMakeRect(data->x, data->y, data->w, data->h); // FIXME: bounds check?
    if([app.bundleID isEqualToString:@"com.ravynos.LoginWindow"])
        winrec.level = kCGOverlayWindowLevelKey;
    else if(data->level >= kCGMinimumWindowLevelKey && data->level <= kCGMaximumWindowLevelKey)
        winrec.level = data->level;
    int len = 0;
    while(data->title[len] != '\0' && len < sizeof(data->title)) ++len;
    winrec.title = [NSString stringWithCString:data->title length:len];
    winrec.icon = nil;

    winrec.shmPath = [NSString stringWithFormat:@"/%@/%u/win/%u", [app bundleID],
        [app pid], winrec.number];
    /* Allocate the whole framebuffer once.  ravyn's POSIX shm cannot be
     * ftruncate()d after it has been mapped, so resizing the window must not
     * resize the shm object (Apple keeps the backing surface reallocatable). */
    NSRect fbBounds = [fb geometry];
    winrec.bufSize = ([fb getDepth]/8) * fbBounds.size.width * fbBounds.size.height;

    /* The surface is 4*w*h bytes in the fb-sized shm; refuse windows (or
     * resizes) whose surface would overrun it on smaller displays. */
    if(!(data->w > 0) || !(data->h > 0) ||
       4.0 * data->w * data->h > (double)winrec.bufSize) {
        NSLog(@"windowCreate surface %gx%g exceeds framebuffer backing %lu",
              data->w, data->h, (unsigned long)winrec.bufSize);
        return 0;
    }

    int shmfd = shm_open([winrec.shmPath cString], O_RDWR|O_CREAT, 0600);
    if(shmfd < 0) {
        NSLog(@"Cannot open shm fd: %s", strerror(errno));
        return 0;
    }

    if(ftruncate(shmfd, winrec.bufSize) < 0)
        NSLog(@"shmfd ftruncate failed: %s", strerror(errno));

    int count = 0;
    kp = kvm_getprocs(kvm, KERN_PROC_PID, [app pid], &count);
    if(count != 1 || kp->ki_pid != [app pid]) {
        NSLog(@"Cannot get client task info! pid %u", [app pid]);
        return 0;
    }

    if(fchown(shmfd, kp->ki_uid, kp->ki_rgid) < 0)
        NSLog(@"shmfd fchown failed: %s", strerror(errno));

    winrec.surfaceBuf = mmap(NULL, winrec.bufSize, PROT_WRITE|PROT_READ, MAP_SHARED|MAP_NOCORE, shmfd, 0);
    close(shmfd);

    if(winrec.surfaceBuf == NULL || winrec.surfaceBuf == MAP_FAILED) {
        winrec.surfaceBuf = NULL;
        winrec.bufSize = 0;
        NSLog(@"Cannot alloc surface memory! %s", strerror(errno));
        return 0;
    }

    winrec.surface = [[O2Surface alloc] initWithBytes:winrec.surfaceBuf width:data->w
            height:data->h bitsPerComponent:8 bytesPerRow:4*(data->w)
            colorSpace:[fb colorSpace]
            bitmapInfo:kCGBitmapByteOrderDefault|kCGImageAlphaPremultipliedFirst];
    winrec.frame = winrec.geometry;

    /* E9 stage trace: opt-in only, so ordinary WindowServer runs stay quiet. */
    if(getenv("RV_E9_TRACE") != NULL)
        NSLog(@"E9-SURFACE window=%u bytes=%lu", winrec.number,
              (unsigned long)winrec.bufSize);

    [app addWindow:winrec];
    [self addWindowByLevel:winrec];
    if(curApp == app)
        curWindow = winrec; // FIXME: is this how macOS behaves?
    if(logLevel >= WS_INFO)
        NSLog(@"windowCreate: success! %@", winrec);
    return winrec.number;
}

-(void)windowModify:(struct wsRPCWindow *)data forApp:(WSAppRecord *)app {
    if(data->state < 0 || data->state >= WIN_STATE_MAX) {
        NSLog(@"windowModify called with invalid state");
        data->state = NORMAL;
    }

    WSWindowRecord *winrec = [app windowWithID:data->windowID];
    if(winrec == nil) {
        NSLog(@"windowModify for unknown window %u", (unsigned)data->windowID);
        return;
    }
    if(!(data->w > 0) || !(data->h > 0) ||
       4.0 * data->w * data->h > (double)winrec.bufSize) {
        NSLog(@"windowModify surface %gx%g exceeds backing %lu, keeping frame",
              data->w, data->h, (unsigned long)winrec.bufSize);
        return;
    }
    int oldState = winrec.state;
    winrec.state = data->state;
    winrec.styleMask = data->style;
    NSRect oldFrame = winrec.geometry;
    winrec.geometry = NSMakeRect(data->x, data->y, data->w, data->h); // FIXME: bounds check?
    if(!NSEqualSizes(winrec.geometry.size, oldFrame.size)) {
        /* The shm object is framebuffer-sized from creation; only the O2Surface
         * geometry changes.  Never ftruncate/mmap an already mapped shm. */
        pthread_mutex_lock(&renderLock);
        if(winrec.surfaceBuf != NULL && winrec.surfaceBuf != MAP_FAILED) {
            winrec.surface = [[O2Surface alloc] initWithBytes:winrec.surfaceBuf
                width:data->w height:data->h bitsPerComponent:8 bytesPerRow:4*(data->w)
                colorSpace:[fb colorSpace]
                bitmapInfo:kCGBitmapByteOrderDefault|kCGImageAlphaPremultipliedFirst];
        } else {
            NSLog(@"Cannot resize surface: no backing store");
        }
        pthread_mutex_unlock(&renderLock);
    }

    int len = 0;
    while(data->title[len] != '\0' && len < sizeof(data->title)) ++len;
    winrec.title = [NSString stringWithCString:data->title length:len];
    winrec.icon = nil;
    winrec.frame = winrec.geometry;

    if(![app.bundleID isEqualToString:@"com.ravynos.LoginWindow"]) {
        if(data->level >= kCGMinimumWindowLevelKey && data->level <= kCGMaximumWindowLevelKey
            && data->level != winrec.level) {
            [self removeWindowByLevel:winrec];
            winrec.level = data->level;
            [self addWindowByLevel:winrec];
        } else {
            /* A state update is also how AppKit reports orderFront: and
             * frame moves.  Apple brings the reordered/moved window to the
             * front of its level; move it to the end of the per-level draw
             * order so the compositor paints it last. */
            [self removeWindowByLevel:winrec];
            [self addWindowByLevel:winrec];
        }
    }

    if(logLevel >= WS_INFO)
        NSLog(@"windowModify %@ win %@", app, winrec);

    if(oldState == MINIMIZED && winrec.state != MINIMIZED)
        [self notifyDock:data length:sizeof(struct wsRPCWindow) 
                withCode:CODE_WINDOW_STATE forApp:app];
}

-(void)addWindowByLevel:(WSWindowRecord *)window {
    if(logLevel >= WS_INFO)
        NSLog(@"addWindowByLevel %@", window);
    [_windows[window.level] addObject:window];
}

-(void)removeWindowByLevel:(WSWindowRecord *)window {
    if(logLevel >= WS_INFO)
        NSLog(@"removeWindowByLevel %@", window);
    pthread_mutex_lock(&renderLock);
    [_windows[window.level] removeObject:window];
    pthread_mutex_unlock(&renderLock);
}

-(void)removeWindowFromAllLevels:(WSWindowRecord *)window {
    if(logLevel >= WS_INFO)
        NSLog(@"removeWindowFromAllLevels %@", window);
    pthread_mutex_lock(&renderLock);
    for(int i = 0; i < kCGNumReservedWindowLevels; ++i)
        [_windows[i] removeObject:window];
    pthread_mutex_unlock(&renderLock);
}

-(void)setShell:(int)shell {
    curShell = shell;
}

-(void)launchShell:(id)object {
    int status;
    siginfo_t siginfo = {0};
    NSString *lwPath = nil;
    uid_t uid = 0;
    gid_t gid = 0;

    while(curShell != NONE) {
        switch(curShell) {
            case LOADING: {
                lwPath = [[NSBundle mainBundle] pathForResource:@"LoadingWindow" ofType:@"app"];
                lwPath = [[NSBundle bundleWithPath:lwPath] executablePath];
                if(!lwPath) {
                    NSLog(@"missing LoginWindow.app!");
                    curShell = LOGINWINDOW;
                    break;
                }

                pid_t pid = fork();
                if(!pid) { // child
                    setuid(65534); // nobody
                    execle([lwPath UTF8String], [[lwPath lastPathComponent] UTF8String], NULL, NULL);
                    exit(1);
                } else if(pid < 0) {
                    NSLog(@"LoadingWindow fork() failed");
                    break;
                }

                waitpid(pid, &status, WEXITED);
                if(WIFEXITED(status) && WEXITSTATUS(status) == 0)
                    curShell = LOGINWINDOW;
                break;
            }
            case LOGINWINDOW:
                // FIXME: can we use load_launchd_jobs_at_loginwindow_prompt() here?
                lwPath = [[NSBundle mainBundle] pathForResource:@"LoginWindow" ofType:@"app"];
                if(!lwPath) {
                    NSLog(@"missing LoginWindow.app!");
                    sleep(1);
                    break;
                }
                lwPath = [[NSBundle bundleWithPath:lwPath] executablePath];
                if(!lwPath) {
                    NSLog(@"missing LoginWindow.app!");
                    sleep(1);
                    break;
                }

                int fds[2];
                pipe(fds);
                pid_t pid = fork();
                if(!pid) { // child
                    close(fds[0]);
                    char fdbuf[12];
                    sprintf(fdbuf, "%d", fds[1]);
                    setuid(65534); // nobody
                    execle([lwPath UTF8String], [[lwPath lastPathComponent] UTF8String], fdbuf, NULL, NULL);
                    exit(1);
                } else {
                    /* While it's running, try to read creds from the pipe. Validate them and
                     * set uid if correct. Return error if not and continue
                     */
                    close(fds[1]);

                    fd_set readfds;
                    FD_ZERO(&readfds);
                    FD_SET(fds[0], &readfds);
                    struct timeval tv = {0, 100000};
                    char credbuf[64];
                    BOOL loggedIn = NO;

                    while(!loggedIn && waitpid(pid, &status, WEXITED|WNOHANG) == 0) {
                        FD_SET(fds[0], &readfds);
                        int ret = select(fds[0] + 1, &readfds, NULL, NULL, &tv);
                        switch(ret) {
                            case -1: perror("select");
                                     kill(pid, SIGTERM);
                                     close(fds[0]);
                                     break;
                            case 0: continue;
                        }
                        int bytes = read(fds[0], credbuf, sizeof(credbuf));
                        credbuf[bytes - 1] = 0;
                        char *pass = &credbuf[strlen(credbuf) + 1];
                        if(pass > (credbuf + bytes)) {
                            NSLog(@"Malformed auth input");
                            continue;
                        }

                        struct passwd *pw = getpwnam(credbuf);
                        if(!pw) {
                            if(logLevel >= WS_WARNING)
                                NSLog(@"Bad username or password (%s)", credbuf);
                            write(fds[0], "FAIL", 5);
                            continue;
                        }
                        char *enc = crypt(pass, pw->pw_passwd);
                        if(strcmp(enc, pw->pw_passwd)) {
                            if(logLevel >= WS_WARNING)
                                NSLog(@"Bad username or password (%s)", credbuf);
                            write(fds[0], "FAIL", 5);
                            continue;
                        }

                        // it must be valid since we got here!
                        uid = pw->pw_uid;
                        gid = pw->pw_gid;
                        write(fds[0], "AUTH", 5);
                        close(fds[0]);
                        close(fds[1]);
                        kill(pid, SIGTERM);
                        loggedIn = YES;
                    }

                    if(loggedIn && uid != 0) {
                        if(logLevel >= WS_WARNING)
                            NSLog(@"Logged in user %u:%u", uid, gid);
                        curShell = DESKTOP;
                    } else
                        NSLog(@"LoginWindow exited without authenticating");
                    break;
                }
                break;
            case DESKTOP: {
                pid_t pid = fork();
                if(pid == 0) {
                    struct passwd *pw = getpwuid(uid);
                    if(!pw) {
                        NSLog(@"uid not found");
                        curShell = LOGINWINDOW;
                        break;
                    }
                    setlogin(pw->pw_name);
                    chdir(pw->pw_dir);

                    login_cap_t *lc = login_getpwclass(pw);
                    if (setusercontext(lc, pw, pw->pw_uid,
                        LOGIN_SETALL & ~(LOGIN_SETLOGIN)) != 0) {
                            perror("setusercontext");
                            exit(-1);
                    }
                    login_close(lc);

                    NSString *path = [[NSBundle mainBundle] pathForResource:@"SystemUIServer" ofType:@"app"];
                    if(path)
                        path = [[NSBundle bundleWithPath:path] executablePath];

                    if(path) {
                        execle([path UTF8String], [path UTF8String], NULL, NULL);
                    }

                    perror("execl");
                    exit(1);
                } else if(pid < 0) {
                    perror("fork");
                    sleep(1);
                    curShell = LOGINWINDOW;
                    break;
                }

                pid_t exited = 0;
                while((exited = wait(&status)) != pid) ;

                switch(WEXITSTATUS(status)) {
                    case EXIT_RESTART: NSLog(@"should restart!");
                                       curShell = NONE;
                                       kill(1, SIGINT);
                                       break;
                    case EXIT_SHUTDOWN: NSLog(@"should shut down!");
                                        curShell = NONE;
                                        kill(1, SIGUSR2);
                                        break;
                    case EXIT_LOGOUT: [self performLogout:uid];
                                      curShell = LOGINWINDOW;
                                      break;
                }
            }
            break;
        }

    }
    [[NSThread currentThread] cancel];
}

-(void)performLogout:(uid_t)uid {
      WSAppRecord *app;

      NSString *cmd = [NSString stringWithFormat:
          @"/bin/launchctl remove com.apple.launchd.peruser.%d", uid];
      system([cmd UTF8String]);

      NSEnumerator *appEnum = [apps objectEnumerator];
      while((app = [appEnum nextObject]) != nil)
          kill(app.pid, SIGTERM);
}

/* Z0: draw the single global menu bar.  Apple draws one menu bar spanning the
 * main display, owned by SystemUIServer, above every normal window.  ravyn
 * folds that into WindowServer's compositor: the title list arrives via
 * CODE_MENU_BAR_TITLES (app name first, then each top-level menu title). */
-(void)drawMenuBarIntoContext:(O2ContextRef)ctx {
    NSUInteger count = [_menuBarTitles count];
    if(count == 0)
        return;

    float fw = _geometry.size.width;
    float fh = _geometry.size.height;
    const float barHeight = 24.0f;

    O2ContextSaveGState(ctx);
    /* Apple's menu bar is a translucent light gray.  Under a plain
     * framebuffer there is nothing to blur, so use its opaque equivalent. */
    O2ContextSetRGBFillColor(ctx, 0.95, 0.95, 0.95, 1);
    O2ContextFillRect(ctx, NSMakeRect(0, fh - barHeight, fw, barHeight));
    /* one-pixel hairline separating the bar from window content */
    O2ContextSetRGBFillColor(ctx, 0.55, 0.55, 0.55, 1);
    O2ContextFillRect(ctx, NSMakeRect(0, fh - barHeight, fw, 1.0f));

    NSGraphicsContext *previous = [NSGraphicsContext currentContext];
    NSGraphicsContext *gc = [NSGraphicsContext graphicsContextWithGraphicsPort:(CGContextRef)ctx
                                                                      flipped:NO];
    [NSGraphicsContext setCurrentContext:gc];

    NSFont *normalFont = [NSFont systemFontOfSize:13.0f];
    /* Apple renders the app name in the menu bar with a heavier weight.
     * The bundled Inter family has no bold face, so use Inter-Medium; the
     * NSFontManager trait conversion would fail and log for Inter-Regular. */
    NSFont *boldFont = [NSFont fontWithName:@"Inter-Medium" size:13.0f];
    if(boldFont == nil)
        boldFont = normalFont;
    NSColor *ink = [NSColor colorWithCalibratedWhite:0.13f alpha:1.0f];
    NSDictionary *normalAttrs = [NSDictionary dictionaryWithObjectsAndKeys:
        normalFont, NSFontAttributeName, ink, NSForegroundColorAttributeName, nil];
    NSDictionary *boldAttrs = [NSDictionary dictionaryWithObjectsAndKeys:
        boldFont, NSFontAttributeName, ink, NSForegroundColorAttributeName, nil];

    CGFloat x = 14.0f;
    for(NSUInteger i = 0; i < count; ++i) {
        NSString *title = [_menuBarTitles objectAtIndex:i];
        NSDictionary *attrs = (i == 0) ? boldAttrs : normalAttrs;
        NSAttributedString *label = [[NSAttributedString alloc]
            initWithString:title attributes:attrs];
        NSSize sz = [label size];
        [label drawAtPoint:NSMakePoint(x, fh - barHeight + 5.0f)];
        x += sz.width + 18.0f;
    }

    [NSGraphicsContext setCurrentContext:previous];
    O2ContextRestoreGState(ctx);
}

/*
 * KEEP THIS RUN LOOP EFFICIENT! It is called every frame to render the entire screen contents.
 */
-(void)run {
    [NSThread detachNewThreadSelector:@selector(launchShell:) toTarget:self withObject:nil];

    // FIXME: lock this to vsync of actual display
    pthread_mutex_lock(&renderLock);
    O2BitmapContext *ctx = [fb context];
    pthread_mutex_unlock(&renderLock);

    BOOL a0LoggedReady = NO;
    NSPoint a0LastCursor = NSMakePoint(-1, -1);

    struct pollfd fds;
    fds.fd = [input fileDescriptor];
    fds.events = POLLIN;

    /* D16 draw proof: RV_DRAW_PROOF paints a persistent magenta rectangle
       into the framebuffer every frame and prints a one-shot marker that
       xnu-boot.sh --screendump can key on.  Magenta is byte-order symmetric
       (R=B=255), so fbcheck's assertion holds for RGBX or BGRX layouts. */
    BOOL drawProof = (getenv("RV_DRAW_PROOF") != NULL);
    BOOL drawProofLogged = NO;
    /* E9 stage trace: opt-in only. */
    BOOL e9Trace = (getenv("RV_E9_TRACE") != NULL);
    BOOL e9LoggedComposite = NO;

    while(ready == YES) {
        /* poll() on the kqueue-backed epoll fd only reports knotes that
         * were triggered; evdev spec-device knotes trigger only after the
         * virtio queue is drained inside evdev_select, which dispatch
         * itself drives. Dispatch every pass (poll just paces) so spec
         * readiness is re-evaluated instead of deadlocking. */
        (void)poll(&fds, 1, 50);
        [input run:self];

        NSPoint cursorTip = [input pointerPos];
        if(!NSEqualPoints(cursorTip, a0LastCursor)) {
            NSLog(@"A0-CURSOR-POS %.0f %.0f", cursorTip.x, cursorTip.y);
            a0LastCursor = cursorTip;
        }

        // FIXME: handle multiple displays here. Use a thread per display?
        pthread_mutex_lock(&renderLock);
        ctx = [fb context];
        pid_t capturedPID = [fb captured];
        if(capturedPID == 0) {
            A0DrawDesktopBackground(ctx, _geometry);
            for(int level = 0; level < kCGNumReservedWindowLevels; ++level) {
                NSArray *wins = _windows[level];
                int count = [wins count];
                for(int i = 0; i < count; ++i) {
                    WSWindowRecord *win = [wins objectAtIndex:i];
                    if(win.state == HIDDEN || win.state == MINIMIZED || win.state == CLOSED)
                        continue;
                    /* Each level is an ordered stack: later entries are
                     * painted last (on top).  Do not special-case curWindow
                     * here — that would pin one app's window on top of every
                     * other app's windows regardless of orderFront:. */
                    [ctx drawImage:win.surface inRect:win.geometry];
                    if(e9Trace && !e9LoggedComposite) {
                        NSLog(@"E9-COMPOSITE window=%u", win.number);
                        e9LoggedComposite = YES;
                    }
                }
            }
            /* Apple's menu bar sits above every normal window. */
            [self drawMenuBarIntoContext:ctx];
            if(drawProof) {
                O2ContextSetRGBFillColor(ctx, 1, 0, 1, 1);
                O2ContextFillRect(ctx, (O2Rect)NSMakeRect(100, 100, 200, 100));
                if(!drawProofLogged) {
                    A14TRACE("A14WS D16WS-DRAW-OK");
                    drawProofLogged = YES;
                }
            }
        }

        if(!a0LoggedReady) {
            NSLog(@"A0WS-READY");
            a0LoggedReady = YES;
        }

        /* A0: draw the cursor LAST so it stays above windows and the menu bar.
         * The whole frame is recomposited every pass, so moving the arrow
         * repairs the damage it left behind (no trails). */
        if(capturedPID == 0) {
            if(cursorHideCount == 0)
                A0DrawArrowCursor(ctx, cursorTip);
            [fb draw];
        } else if(cursorHideCount == 0) {
            [fb beginCursorOverlay];
            A0DrawArrowCursor([fb cursorOverlayContext], cursorTip);
            [fb presentCursorOverlay];
        } else {
            [fb draw];
        }
        pthread_mutex_unlock(&renderLock);
    }
}

- (void)rpcMainDisplayID:(PortMessage *)msg {
    uint32_t ID = [(WSDisplay *)fb getDisplayID];
    struct wsRPCSimple reply = { kCGMainDisplayID, sizeof(uint32_t)*4, ID, 0, 0, 0 };
    [self sendInlineData:&reply length:sizeof(reply) withCode:MSG_ID_RPC toPort:msg->descriptor.name];
}

- (void)rpcGetOnlineDisplayList:(PortMessage *)msg {
    size_t size = sizeof(struct wsRPCBase) + sizeof(uint32_t)*[displays count];
    uint8_t *list = malloc(size);
    struct wsRPCBase *p = (struct wsRPCBase *)list;
    p->code = kCGGetOnlineDisplayList;
    p->len = 0;
    uint32_t *q = (uint32_t *)(list + sizeof(struct wsRPCBase));
    int j = 0;
    for(int i = 0; i < [displays count]; ++i) {
        WSDisplay *d = [displays objectAtIndex:i];
        if([d isOnline])
            q[j++] = [d getDisplayID];
    }
    p->len = j * sizeof(uint32_t);
    [self sendInlineData:list length:size withCode:MSG_ID_RPC toPort:msg->descriptor.name];
    free(list);
}

- (void)rpcGetActiveDisplayList:(PortMessage *)msg {
    size_t size = sizeof(struct wsRPCBase) + sizeof(uint32_t)*[displays count];
    uint8_t *list = malloc(size);
    struct wsRPCBase *p = (struct wsRPCBase *)list;
    p->code = kCGGetActiveDisplayList;
    p->len = 0;
    uint32_t *q = (uint32_t *)(list + sizeof(struct wsRPCBase));
    int j = 0;
    for(int i = 0; i < [displays count]; ++i) {
        WSDisplay *d = [displays objectAtIndex:i];
        if([d isActive])
            q[j++] = [d getDisplayID];
    }
    p->len = j * sizeof(uint32_t);
    [self sendInlineData:list length:size withCode:MSG_ID_RPC toPort:msg->descriptor.name];
    free(list);
}

- (void)rpcGetDisplaysWithOpenGLDisplayMask:(PortMessage *)msg {
    struct wsRPCSimple *args = (struct wsRPCSimple *)msg->data;
    CGOpenGLDisplayMask mask = args->val1;

    size_t size = sizeof(struct wsRPCBase) + sizeof(uint32_t)*[displays count];
    uint8_t *list = malloc(size);
    struct wsRPCBase *p = (struct wsRPCBase *)list;
    p->code = kCGGetDisplaysWithOpenGLDisplayMask;
    p->len = 0;
    uint32_t *q = (uint32_t *)(list + sizeof(struct wsRPCBase));
    int j = 0;
    for(int i = 0; i < [displays count]; ++i) {
        WSDisplay *d = [displays objectAtIndex:i];
        if([d openGLMask] & mask)
            q[j++] = [d getDisplayID];
    }
    p->len = j * sizeof(uint32_t);
    [self sendInlineData:list length:size withCode:MSG_ID_RPC toPort:msg->descriptor.name];
    free(list);
}

- (void)rpcGetDisplaysWithPoint:(PortMessage *)msg {
    struct wsRPCSimple *args = (struct wsRPCSimple *)msg->data;
    NSPoint point = NSMakePoint(args->val1, args->val2);

    size_t size = sizeof(struct wsRPCBase) + sizeof(uint32_t)*[displays count];
    uint8_t *list = malloc(size);
    struct wsRPCBase *p = (struct wsRPCBase *)list;
    p->code = kCGGetDisplaysWithPoint;
    p->len = 0;
    uint32_t *q = (uint32_t *)(list + sizeof(struct wsRPCBase));
    int j = 0;
    for(int i = 0; i < [displays count]; ++i) {
        WSDisplay *d = [displays objectAtIndex:i];
        if(NSPointInRect(point, [d geometry])) // FIXME: this should refer to global coordinates
            q[j++] = [d getDisplayID];
    }
    p->len = j * sizeof(uint32_t);
    [self sendInlineData:list length:size withCode:MSG_ID_RPC toPort:msg->descriptor.name];
    free(list);
}

- (void)rpcGetDisplaysWithRect:(PortMessage *)msg {
    struct wsRPCSimple *args = (struct wsRPCSimple *)msg->data;
    NSRect rect = NSMakeRect(args->val1, args->val2, args->val3, args->val4);

    size_t size = sizeof(struct wsRPCBase) + sizeof(uint32_t)*[displays count];
    uint8_t *list = malloc(size);
    struct wsRPCBase *p = (struct wsRPCBase *)list;
    p->code = kCGGetDisplaysWithRect;
    p->len = 0;
    uint32_t *q = (uint32_t *)(list + sizeof(struct wsRPCBase));
    int j = 0;
    for(int i = 0; i < [displays count]; ++i) {
        WSDisplay *d = [displays objectAtIndex:i];
        if(NSIntersectsRect([d geometry], rect)) // FIXME: this should refer to global coordinates
            q[j++] = [d getDisplayID];
    }
    p->len = j * sizeof(uint32_t);
    [self sendInlineData:list length:size withCode:MSG_ID_RPC toPort:msg->descriptor.name];
    free(list);
}

- (void)rpcOpenGLDisplayMaskToDisplayID:(PortMessage *)msg {
    struct wsRPCSimple *args = (struct wsRPCSimple *)msg->data;
    CGOpenGLDisplayMask mask = args->val1;

    struct wsRPCSimple reply = {0};
    reply.base.code = kCGOpenGLDisplayMaskToDisplayID;
    reply.val1 = kCGNullDirectDisplay;
    reply.base.len = 4;

    for(int i = 0; i < [displays count]; ++i) {
        WSDisplay *d = [displays objectAtIndex:i];
        if([d openGLMask] & mask)
            reply.val1 = [d getDisplayID];
    }
    [self sendInlineData:&reply length:sizeof(reply) withCode:MSG_ID_RPC toPort:msg->descriptor.name];
}

- (void)rpcDisplayIDToOpenGLDisplayMask:(PortMessage *)msg {
    struct wsRPCSimple *args = (struct wsRPCSimple *)msg->data;
    CGDirectDisplayID ID = args->val1;

    struct wsRPCSimple reply = {0};
    reply.base.code = kCGDisplayIDToOpenGLDisplayMask;
    reply.base.len = 4;

    for(int i = 0; i < [displays count]; ++i) {
        WSDisplay *d = [displays objectAtIndex:i];
        if([d getDisplayID] == ID)
            reply.val1 = [d openGLMask];
    }
    [self sendInlineData:&reply length:sizeof(reply) withCode:MSG_ID_RPC toPort:msg->descriptor.name];
}

- (void)rpcDisplayCapture:(PortMessage *)msg {
    struct wsRPCSimple *args = (struct wsRPCSimple *)msg->data;
    WSDisplay *display = [self displayWithID:args->val1];
    struct wsRPCSimple reply = { {kCGDisplayCaptureWithOptions, 4}, kCGErrorSuccess };
    if(!display || [display capture:msg->pid withOptions:args->val2] != YES)
        reply.val1 = kCGErrorFailure;
    [self sendInlineData:&reply length:sizeof(reply) withCode:MSG_ID_RPC toPort:msg->descriptor.name];
}

- (void)rpcDisplayRelease:(PortMessage *)msg {
    struct wsRPCSimple *args = (struct wsRPCSimple *)msg->data;
    WSDisplay *display = [self displayWithID:args->val1];
    struct wsRPCSimple reply = { {kCGDisplayRelease, 4}, kCGErrorSuccess };
    if(!display)
        reply.val1 = kCGErrorFailure;
    else
        [display releaseCapture];
    [self sendInlineData:&reply length:sizeof(reply) withCode:MSG_ID_RPC toPort:msg->descriptor.name];
}

- (void)rpcCaptureAllDisplays:(PortMessage *)msg {
    struct wsRPCSimple *args = (struct wsRPCSimple *)msg->data;
    WSDisplay *display = nil;
    struct wsRPCSimple reply = { {kCGCaptureAllDisplaysWithOptions, 4}, kCGErrorSuccess };
    for(int i = 0; i < [displays count]; ++i) {
        display = [displays objectAtIndex:i];
        if([display capture:msg->pid withOptions:args->val1] != YES) {
            [displays makeObjectsPerformSelector:@selector(releaseCapture)];
            reply.val1 = kCGErrorFailure;
            break;
        }
    }
    [self sendInlineData:&reply length:sizeof(reply) withCode:MSG_ID_RPC toPort:msg->descriptor.name];
}

- (void)rpcReleaseAllDisplays:(PortMessage *)msg {
    [displays makeObjectsPerformSelector:@selector(releaseCapture)];
    struct wsRPCSimple reply = { {kCGReleaseAllDisplays, 4}, kCGErrorSuccess };
    [self sendInlineData:&reply length:sizeof(reply) withCode:MSG_ID_RPC toPort:msg->descriptor.name];
}

/* Conceptually, this function returns a pointer to the graphics context
 * owned by WindowServer, that the client app can then write to. Apple
 * probably does this with Mach shared memory, which we don't have. We do
 * it with SysV SHM segments
 */
- (void)rpcDisplayGetDrawingContext:(PortMessage *)msg {
    struct wsRPCSimple *args = (struct wsRPCSimple *)msg->data;
    struct wsRPCSimple reply = { {kCGDisplayGetDrawingContext, 4}, 0};
    WSDisplay *display = [self displayWithID:args->val1];
    if(display) {
        reply.val1 = [display getCapturedContextID];
    }
    [self sendInlineData:&reply length:sizeof(reply) withCode:MSG_ID_RPC toPort:msg->descriptor.name];
}

// FIXME: I think this is supposed to be only for apps that have captured the display?
- (void)rpcDisplayCreateImageForRect:(PortMessage *)msg {
    struct wsRPCSimple *args = (struct wsRPCSimple *)msg->data;
    struct wsRPCSimple reply = { {kCGDisplayCreateImageForRect, 4}, 0 };
    WSDisplay *display = [self displayWithID:args->val1];
    if(display) {
        O2Rect rect;
        rect.origin.x = (args->val2 & 0xFFFF0000) >> 16;
        rect.origin.y = (args->val2 & 0xFFFF);
        rect.size.width = (args->val3 & 0xFFFF0000) >> 16;
        rect.size.height = (args->val3 & 0xFFFF);
        O2ImageRef img = [display imageForRect:rect];
        int imglen = 0;
        if(img) {
            imglen = O2ImageGetBytesPerRow(img) * O2ImageGetHeight(img);
            reply.val1 = shmget(args->val1 ^ random(), imglen, IPC_CREAT|0666);
        }
        if(reply.val1) {
            uint8_t *p = shmat(reply.val1, NULL, 0);
            if(!p)
                shmctl(reply.val1, IPC_RMID, NULL);
            else {
                memcpy(p, [img directBytes], imglen);
                shmdt(p);
            }
        }
        if(img)
            O2ImageRelease(img);
    }
    [self sendInlineData:&reply length:sizeof(reply) withCode:MSG_ID_RPC toPort:msg->descriptor.name];
}

// Configuring Displays
-(void)rpcCompleteDisplayConfiguration:(PortMessage *)msg {
    struct _CGDisplayConfigInner *inner = (struct _CGDisplayConfigInner *)msg->data;
    struct wsRPCSimple reply = { {kCGCompleteDisplayConfiguration, 4}, 0 };

    if(logLevel >= WS_INFO)
        NSLog(@"configuring displays. rpc={%u %u}, length %u option %u", 
                inner->rpc.code, inner->rpc.len, inner->length, inner->option);
    int i = sizeof(struct _CGDisplayConfigInner);

    CGError ret = kCGErrorSuccess; // let's be optimistic
 
    while(i < inner->length) {
        char *p = (char *)inner + i;
        int opcode = *(uint32_t *)p;
        switch(opcode) {
            case CGDISPCFG_MIRROR: {
                struct _CGDispCfgMirror *op = p;
                if(logLevel >= WS_INFO)
                    NSLog(@"mirroring: %x %x", op->display, op->primary);
                WSDisplay *display = [self displayWithID:op->display];
                WSDisplay *primary = [self displayWithID:op->primary];
                i += sizeof(struct _CGDispCfgMirror);
                if(display == nil || primary == nil) {
                    ret = kCGErrorIllegalArgument;
                    break;
                }
                if([display mirror:primary] == NO)
                    ret = kCGErrorFailure;
                break;
            }
            case CGDISPCFG_ORIGIN: {
                struct _CGDispCfgOrigin *op = p;
                if(logLevel >= WS_INFO)
                    NSLog(@"set origin: %x %d,%d", op->display, op->x, op->y);
                i += sizeof(struct _CGDispCfgOrigin);
                WSDisplay *display = [self displayWithID:op->display];
                if(display == nil) {
                    ret = kCGErrorIllegalArgument;
                    break;
                }
                if([display setOriginX:op->x Y:op->y] == NO)
                    ret = kCGErrorFailure;
                break;
            }
            case CGDISPCFG_MODE: {
                struct _CGDispCfgMode *op = p;
                if(logLevel >= WS_INFO)
                    NSLog(@"set mode: %x %u %u %.2f %08x", op->display, op->mode.width,
                            op->mode.height, op->mode.refresh, op->mode.flags);
                WSDisplay *display = [self displayWithID:op->display];
                i += sizeof(struct _CGDispCfgMode);
                if(display == nil) {
                    ret = kCGErrorIllegalArgument;
                    break;
                }
                if([display setMode:&op->mode] == NO)
                    ret = kCGErrorFailure;
                break;
            }
            default:
                 NSLog(@"Unknown display configuration command");
                 i = inner->length;
                 break;
        };

        if(ret != kCGErrorSuccess)
            break;
    }

    if(ret == kCGErrorSuccess) {
        [displays makeObjectsPerformSelector:
            inner->option == kCGConfigureForAppOnly
                ? @selector(saveAppConfig)
                : inner->option == kCGConfigureForSession
                    ? @selector(saveSessionConfig)
                    : @selector(savePermanentConfig)
            withObject:nil];
    } else {
        // FIXME: roll back any changes to our saved config if something failed
    }

    reply.val1 = ret;
    [self sendInlineData:&reply length:sizeof(reply) withCode:MSG_ID_RPC toPort:msg->descriptor.name];
}

-(void)rpcRestorePermanentDisplayConfiguration:(PortMessage *)msg {
    [displays makeObjectsPerformSelector:@selector(restorePermanentConfig) withObject:nil];
}

// Getting the Display Configuration
-(void)rpcDisplayCopyColorSpace:(PortMessage *)msg {
    // FIXME: not implemented yet
}

-(void)rpcDisplayStateFlags:(PortMessage *)msg {
    struct wsRPCSimple *args = (struct wsRPCSimple *)msg->data;
    struct wsRPCSimple reply = { {kCGDisplayStateFlags, 4}, 0};
    WSDisplay *display = [self displayWithID:args->val1];
    if(display) {
        reply.val1 = [display flags];
    }
    [self sendInlineData:&reply length:sizeof(reply) withCode:MSG_ID_RPC toPort:msg->descriptor.name];
}

-(void)rpcDisplayMirrorsDisplay:(PortMessage *)msg {
    struct wsRPCSimple *args = (struct wsRPCSimple *)msg->data;
    struct wsRPCSimple reply = { {kCGDisplayMirrorsDisplay, 4}, 0};
    WSDisplay *display = [self displayWithID:args->val1];
    if(display) {
        WSDisplay *primary = [display mirrorOf];
        if(primary)
            reply.val1 = [primary getDisplayID];
    }
    [self sendInlineData:&reply length:sizeof(reply) withCode:MSG_ID_RPC toPort:msg->descriptor.name];
}

-(void)rpcDisplayModelNumber:(PortMessage *)msg {
    struct wsRPCSimple *args = (struct wsRPCSimple *)msg->data;
    struct wsRPCSimple reply = { {kCGDisplayModelNumber, 4}, 0};
    WSDisplay *display = [self displayWithID:args->val1];
    if(display) {
        reply.val1 = [display modelNumber];
    }
    [self sendInlineData:&reply length:sizeof(reply) withCode:MSG_ID_RPC toPort:msg->descriptor.name];
}

-(void)rpcDisplayPrimaryDisplay:(PortMessage *)msg {
    struct wsRPCSimple *args = (struct wsRPCSimple *)msg->data;
    struct wsRPCSimple reply = { {kCGDisplayPrimaryDisplay, 4}, args->val1};
    WSDisplay *display = [self displayWithID:args->val1];
    if(display) {
        WSDisplay *primary = [display primaryDisplay];
        if(primary)
            reply.val1 = [primary getDisplayID];
    }
    [self sendInlineData:&reply length:sizeof(reply) withCode:MSG_ID_RPC toPort:msg->descriptor.name];
}

-(void)rpcDisplayRotation:(PortMessage *)msg {
    struct wsRPCSimple *args = (struct wsRPCSimple *)msg->data;
    struct wsRPCSimple reply = { {kCGDisplayRotation, 4}, 0};
    WSDisplay *display = [self displayWithID:args->val1];
    if(display) {
        reply.val1 = (uint32_t)[display rotation];
    }
    [self sendInlineData:&reply length:sizeof(reply) withCode:MSG_ID_RPC toPort:msg->descriptor.name];
}

-(void)rpcDisplayScreenSize:(PortMessage *)msg {
    struct wsRPCSimple *args = (struct wsRPCSimple *)msg->data;
    struct wsRPCSimple reply = { {kCGDisplayScreenSize, 8}, 0};
    WSDisplay *display = [self displayWithID:args->val1];
    if(display) {
        CGSize size = [display screenSizeMM];
        reply.val1 = (uint32_t)size.width;
        reply.val2 = (uint32_t)size.height;
    }
    [self sendInlineData:&reply length:sizeof(reply) withCode:MSG_ID_RPC toPort:msg->descriptor.name];
}

-(void)rpcDisplaySerialNumber:(PortMessage *)msg {
    struct wsRPCSimple *args = (struct wsRPCSimple *)msg->data;
    struct wsRPCSimple reply = { {kCGDisplaySerialNumber, 4}, 0};
    WSDisplay *display = [self displayWithID:args->val1];
    if(display) {
        reply.val1 = [display serialNumber];
    }
    [self sendInlineData:&reply length:sizeof(reply) withCode:MSG_ID_RPC toPort:msg->descriptor.name];
}

-(void)rpcDisplayUnitNumber:(PortMessage *)msg {
    struct wsRPCSimple *args = (struct wsRPCSimple *)msg->data;
    struct wsRPCSimple reply = { {kCGDisplayUnitNumber, 4}, 0};
    WSDisplay *display = [self displayWithID:args->val1];
    if(display) {
        reply.val1 = [displays indexOfObject:display];
    }
    [self sendInlineData:&reply length:sizeof(reply) withCode:MSG_ID_RPC toPort:msg->descriptor.name];
}

-(void)rpcDisplayVendorNumber:(PortMessage *)msg {
    struct wsRPCSimple *args = (struct wsRPCSimple *)msg->data;
    struct wsRPCSimple reply = { {kCGDisplayVendorNumber, 4}, 0};
    WSDisplay *display = [self displayWithID:args->val1];
    if(display) {
        reply.val1 = [display vendorNumber];
    }
    [self sendInlineData:&reply length:sizeof(reply) withCode:MSG_ID_RPC toPort:msg->descriptor.name];
}

// Retrieving Display Parameters
-(void)rpcDisplayBounds:(PortMessage *)msg {
    struct wsRPCSimple *args = (struct wsRPCSimple *)msg->data;
    struct wsRPCSimple reply = { {kCGDisplayBounds, 16}, 0, 0, 0, 0 };
    WSDisplay *display = [self displayWithID:args->val1];
    if(display) {
        CGRect rect = [display geometry];
        reply.val1 = rect.origin.x;
        reply.val2 = rect.origin.y;
        reply.val3 = rect.size.width;
        reply.val4 = rect.size.height;
    }
    [self sendInlineData:&reply length:sizeof(reply) withCode:MSG_ID_RPC toPort:msg->descriptor.name];
}

// Creating and Managing Display Modes
-(void)rpcDisplayCopyDisplayMode:(PortMessage *)msg {
    struct wsRPCSimple *args = (struct wsRPCSimple *)msg->data;
    struct {
        struct wsRPCBase base;
        struct CGDisplayMode mode;
    } reply;
    reply.base.code = kCGDisplayCopyDisplayMode;
    reply.base.len = 0;
    
    WSDisplay *display = [self displayWithID:args->val1];
    if(display) {
        reply.base.len = sizeof(struct CGDisplayMode);
        struct CGDisplayMode *mode = [display currentMode];
        memcpy(&reply.mode, mode, sizeof(struct CGDisplayMode));
    }
    [self sendInlineData:&reply length:sizeof(reply) withCode:MSG_ID_RPC toPort:msg->descriptor.name];
}

-(void)rpcDisplayCopyAllDisplayModes:(PortMessage *)msg {
    struct wsRPCSimple *args = (struct wsRPCSimple *)msg->data;
    struct {
        struct wsRPCBase base;
        struct CGDisplayMode mode[32];
    } reply;
    reply.base.code = kCGDisplayCopyAllDisplayModes;
    reply.base.len = 0;
    
    WSDisplay *display = [self displayWithID:args->val1];
    if(display) {
        CFArrayRef allModes = [display allModes];
        for(int i = 0; i < CFArrayGetCount(allModes); ++i) {
            memcpy(&reply.mode[i], CFArrayGetValueAtIndex(allModes, i), sizeof(struct CGDisplayMode));
            reply.base.len += sizeof(struct CGDisplayMode);
        }
    }
    [self sendInlineData:&reply length:sizeof(reply) withCode:MSG_ID_RPC toPort:msg->descriptor.name];
}

-(void)rpcDisplaySetDisplayMode:(PortMessage *)msg {
    struct wsRPCSimple *args = (struct wsRPCSimple *)msg->data;
    struct wsRPCSimple reply = { {kCGDisplaySetDisplayMode, 4}, kCGErrorIllegalArgument, 0, 0, 0 };
    
    WSDisplay *display = [self displayWithID:args->val1];
    if(display) {
        struct CGDisplayMode *mode = &(args->val2);
        if([display setMode:mode])
            reply.val1 = kCGErrorSuccess;
        else
            reply.val1 = kCGErrorFailure;
    }
    [self sendInlineData:&reply length:sizeof(reply) withCode:MSG_ID_RPC toPort:msg->descriptor.name];
}

// Adjusting Display Gamma
-(void)rpcSetDisplayTransferByFormula:(PortMessage *)msg {
    struct {
        struct wsRPCBase base;
        uint32_t display;
        CGGammaValue vals[9];
    } *data = msg->data;

    int ret = kCGErrorIllegalArgument;
    WSDisplay *display = [self displayWithID:data->display];
    int count = 0;
    if(display)
        count = [display gammaTableSize];

    float *red, *green, *blue;
    float redMin, redMax, redGamma;
    float greenMin, greenMax, greenGamma;
    float blueMin, blueMax, blueGamma;

    if(count > 0) {
        redMin = data->vals[0];
        redMax = data->vals[1];
        redGamma = data->vals[2];
        greenMin = data->vals[3];
        greenMax = data->vals[4];
        greenGamma = data->vals[5];
        blueMin = data->vals[6];
        blueMax = data->vals[7];
        blueGamma = data->vals[8];

        red = malloc(sizeof(float)*count);
        green = malloc(sizeof(float)*count);
        blue = malloc(sizeof(float)*count);
    }

    ret = kCGErrorFailure;
    if(red && green && blue && count > 2) {
        red[0] = redMin + ((redMax - redMin) * pow(0, redGamma)); 
        green[0] = greenMin + ((greenMax - greenMin) * pow(0.0, greenGamma)); 
        blue[0] = blueMin + ((blueMax - blueMin) * pow(0, blueGamma)); 

        float increment = 1.0/(float)(count - 2);
        int j = 1;
        for(float i = increment; j < count && i < 1.0; i += increment) {
            red[j] = redMin + ((redMax - redMin) * pow(i, redGamma));
            green[j] = greenMin + ((greenMax - greenMin) * pow(i, greenGamma));
            blue[j] = blueMin + ((blueMax - blueMin) * pow(i, blueGamma));
            ++j;
        }

        red[count] = redMin + ((redMax - redMin) * pow(1.0, redGamma)); 
        green[count] = greenMin + ((greenMax - greenMin) * pow(1.0, greenGamma)); 
        blue[count] = blueMin + ((blueMax - blueMin) * pow(1.0, blueGamma)); 
        
        ret = [display loadGammaTable:red green:green blue:blue] ? kCGErrorSuccess : kCGErrorFailure;

        free(red);
        free(green);
        free(blue);
    }

    struct wsRPCSimple reply = { {kCGSetDisplayTransferByFormula, 4}, 0, 0, 0, 0 };
    reply.val1 = ret;
    [self sendInlineData:&reply length:sizeof(reply) withCode:MSG_ID_RPC toPort:msg->descriptor.name];
}

-(void)rpcGetDisplayTransferByFormula:(PortMessage *)msg {
    struct {
        struct wsRPCBase base;
        uint32_t display;
        CGGammaValue vals[9];
    } *data = msg->data;

    int ret = kCGErrorIllegalArgument;
    WSDisplay *display = [self displayWithID:data->display];
    int count = 0;
    if(display)
        count = [display gammaTableSize];

    float *red, *green, *blue;
    if(count > 0) {
        red = malloc(sizeof(float)*count);
        green = malloc(sizeof(float)*count);
        blue = malloc(sizeof(float)*count);
    }

    ret = kCGErrorFailure;
    data->vals[0] = 1; // redMin
    data->vals[1] = 0; // redMax
    data->vals[3] = 1; // greenMin
    data->vals[4] = 0; // greenMax
    data->vals[6] = 1; // blueMin
    data->vals[7] = 0; // blueMax

    float gamma;
    if(red && green && blue && count > 0) {
        for(int i = 0; i < count; ++i) {
            gamma = red[i];
            if(gamma < data->vals[0])
                data->vals[0] = gamma; // new minimum
            if(gamma > data->vals[1])
                data->vals[1] = gamma; // new maximum

            gamma = green[i];
            if(gamma < data->vals[3])
                data->vals[0] = gamma; // new minimum
            if(gamma > data->vals[4])
                data->vals[1] = gamma; // new maximum

            gamma = blue[i];
            if(gamma < data->vals[6])
                data->vals[0] = gamma; // new minimum
            if(gamma > data->vals[7])
                data->vals[1] = gamma; // new maximum
        }

        free(red);
        free(green);
        free(blue);

        [display getGammaCoefficientRed:&data->vals[2] green:&data->vals[5] blue:&data->vals[8]];
    }

    data->base.len = 3 * count  * sizeof(CGGammaValue) + 4;
    data->display = ret;
    [self sendInlineData:msg->data length:sizeof(msg->data) withCode:MSG_ID_RPC toPort:msg->descriptor.name];
}

-(void)rpcSetDisplayTransferByTable:(PortMessage *)msg {
    struct wsRPCSimple *args = msg->data;
    int len = args->base.len - 4;
    int entries = len / (3*sizeof(CGGammaValue));

    int ret = kCGErrorIllegalArgument;
    WSDisplay *display = [self displayWithID:args->val1];

    if(display) {
        ret = kCGErrorFailure;
        int count = [display gammaTableSize];

        float *red = malloc(sizeof(float)*count);
        float *green = malloc(sizeof(float)*count);
        float *blue = malloc(sizeof(float)*count);

        float *p = &(args->val2);
        for(int i = 0; i < count && i < entries; ++i) {
            float r = *p++;
            float g = *p++;
            float b = *p++;
            if(red)
                red[i] = r;
            if(green)
                green[i] = g;
            if(blue)
                blue[i] = b;
        }
        if(red && green && blue)
            ret = [display loadGammaTable:red green:green blue:blue] ? kCGErrorSuccess : kCGErrorFailure;
    }

    struct wsRPCSimple reply = { {kCGSetDisplayTransferByTable, 4}, 0, 0, 0, 0 };
    reply.val1 = ret;
    [self sendInlineData:&reply length:sizeof(reply) withCode:MSG_ID_RPC toPort:msg->descriptor.name];
}

-(void)rpcGetDisplayTransferByTable:(PortMessage *)msg {
    struct wsRPCSimple *args = msg->data;
    WSDisplay *display = [self displayWithID:args->val1];

    struct { CGGammaValue r; CGGammaValue g; CGGammaValue b; } *vals = &(args->val1);
    if(display) {
        int count = [display gammaTableSize];

        float *red = malloc(sizeof(float)*count);
        float *green = malloc(sizeof(float)*count);
        float *blue = malloc(sizeof(float)*count);
        if(red && green && blue && count > 0) {
            [display getGammaTablesWithCapacity:count red:red green:green blue:blue];

            int i = 0;
            while(vals < (msg->data + sizeof(msg->data))) {
                vals->r = red[i];
                vals->g = green[i];
                vals->b = blue[i];
                vals += sizeof(CGGammaValue) * 3;
                ++i;
            }
        }

        free(red);
        free(green);
        free(blue);
    }
    args->base.len = (uint8_t *)vals - msg->data;
    [self sendInlineData:msg->data length:sizeof(msg->data) withCode:MSG_ID_RPC toPort:msg->descriptor.name];
}

-(void)rpcSetDisplayTransferByByteTable:(PortMessage *)msg {
    struct wsRPCSimple *args = msg->data;
    int len = args->base.len - 4;
    int entries = len / 3;

    int ret = kCGErrorIllegalArgument;
    WSDisplay *display = [self displayWithID:args->val1];

    if(display) {
        ret = kCGErrorFailure;
        int count = [display gammaTableSize];

        uint8_t *red = malloc(count);
        uint8_t *green = malloc(count);
        uint8_t *blue = malloc(count);

        float *p = &(args->val2);
        for(int i = 0; i < count && i < entries; ++i) {
            uint8_t r = *p++;
            uint8_t g = *p++;
            uint8_t b = *p++;
            if(red)
                red[i] = r;
            if(green)
                green[i] = g;
            if(blue)
                blue[i] = b;
        }
        if(red && green && blue)
            ret = [display load8BitGammaTable:red green:green blue:blue] ? kCGErrorSuccess : kCGErrorFailure;
    }

    struct wsRPCSimple reply = { {kCGSetDisplayTransferByByteTable, 4}, 0, 0, 0, 0 };
    reply.val1 = ret;
    [self sendInlineData:&reply length:sizeof(reply) withCode:MSG_ID_RPC toPort:msg->descriptor.name];
}

-(void)rpcDisplayRestoreColorSyncSettings:(PortMessage *)msg {
    [displays makeObjectsPerformSelector:@selector(loadDefaultGamma) withObject:nil];
}

-(void)rpcDisplayGammaTableCapacity:(PortMessage *)msg {
    struct wsRPCSimple *args = msg->data;
    int ret = 0;
    WSDisplay *display = [self displayWithID:args->val1];
    struct wsRPCSimple reply = { {kCGDisplayGammaTableCapacity, 4}, 0, 0, 0, 0 };
    reply.val1 = display ? [display gammaTableSize] : 0;
    [self sendInlineData:&reply length:sizeof(reply) withCode:MSG_ID_RPC toPort:msg->descriptor.name];
}

// Controlling the Mouse Cursor
-(void)rpcDisplayHideCursor:(PortMessage *)msg {
    /* Host probe (A0/A3): any process may hide/show the cursor; Apple imposes
     * no frontmost-app restriction.  The old msg->pid == [curApp pid] gate
     * returned kCGErrorCannotComplete (1004) to background apps where the
     * host returns 0.  Keep hide/show balanced so the cursor is not lost. */
    (void)msg;
    cursorHideCount++;
    struct wsRPCSimple data;
    data.base.code = kCGDisplayHideCursor;
    data.base.len = 4;
    data.val1 = kCGErrorSuccess;
    [self sendInlineData:&data length:sizeof(data) withCode:MSG_ID_RPC toPort:msg->descriptor.name];
}

-(void)rpcDisplayShowCursor:(PortMessage *)msg {
    /* Apple balances hide/show; an unmatched show is a no-op, not a negative
     * count that would hide the cursor forever.  No frontmost-app gate. */
    (void)msg;
    if(cursorHideCount > 0)
        cursorHideCount--;
    struct wsRPCSimple data;
    data.base.code = kCGDisplayShowCursor;
    data.base.len = 4;
    data.val1 = kCGErrorSuccess;
    [self sendInlineData:&data length:sizeof(data) withCode:MSG_ID_RPC toPort:msg->descriptor.name];
}

-(void)rpcDisplayMoveCursorToPoint:(PortMessage *)msg {
    struct wsRPCSimple *data = msg->data;
    int ret = kCGErrorIllegalArgument;
    WSDisplay *display = [self displayWithID:data->val1];

    if(display) {
        ret = kCGErrorSuccess;
        CGRect bounds = [display geometry];
        double x = clipTo(data->val2, bounds.origin.x, bounds.size.width);
        double y = clipTo(data->val3, bounds.origin.y, bounds.size.height);
        [input setPointerPos:NSMakePoint(x, y)];
    }
    struct wsRPCSimple reply;
    reply.base.code = kCGDisplayMoveCursorToPoint;
    reply.base.len = 4;
    reply.val1 = ret;
    [self sendInlineData:&reply length:sizeof(reply) withCode:MSG_ID_RPC toPort:msg->descriptor.name];
}

-(void)rpcAssociateMouseAndMouseCursorPosition:(PortMessage *)msg {
    struct wsRPCSimple data;
    int ret = kCGErrorFailure;

    WSAppRecord *app = WSAppForMessage(apps, msg);
    if(app) {
        ret = kCGErrorSuccess;
        [app mouseCursorConnected:((struct wsRPCSimple *)msg->data)->val1];
    }
    data.base.code = kCGAssociateMouseAndMouseCursorPosition;
    data.base.len = 4;
    data.val1 = ret;
    [self sendInlineData:&data length:sizeof(data) withCode:MSG_ID_RPC toPort:msg->descriptor.name];
}

// FIXME: this should be in Global Coordinate Space (all displays)
-(void)rpcWarpMouseCursorPosition:(PortMessage *)msg {
    struct wsRPCSimple *data = msg->data;
    int ret = kCGErrorIllegalArgument;
    WSDisplay *display = [self displayWithID:data->val1];
    double x, y;

    if(display) {
        /* Apple's message layout: display ID, then x, then y. */
        x = data->val2;
        y = data->val3;
    } else {
        /* The ravyn CoreGraphics client packs {x, y} into val1/val2 with no
         * display ID; accept that layout on the single framebuffer display
         * so CGWarpMouseCursorPosition() can place the pointer in a title bar. */
        display = fb;
        x = data->val1;
        y = data->val2;
    }

    if(display) {
        ret = kCGErrorSuccess;
        CGRect bounds = [display geometry];
        x = clipTo(x, bounds.origin.x, bounds.size.width);
        y = clipTo(y, bounds.origin.y, bounds.size.height);
        [input setPointerPos:NSMakePoint(x, y)];
    }

    struct wsRPCSimple reply;
    reply.base.code = kCGWarpMouseCursorPosition;
    reply.base.len = 4;
    reply.val1 = ret;
    [self sendInlineData:&reply length:sizeof(reply) withCode:MSG_ID_RPC toPort:msg->descriptor.name];
}

-(void)rpcGetLastMouseDelta:(PortMessage *)msg {
    struct wsRPCSimple data;
    NSPoint pos = [input pointerPos];
    data.base.code = kCGGetLastMouseDelta;
    data.base.len = 8;
    data.val1 = pos.x;
    data.val2 = pos.y;
    [self sendInlineData:&data length:sizeof(data) withCode:MSG_ID_RPC toPort:msg->descriptor.name];
}

/* SLSGetCurrentCursorLocation: return the real WS pointer position as two
 * doubles (kCGGetLastMouseDelta truncates to uint32, so it cannot serve the
 * SLS getter).  No new Apple wire protocol is involved: this is a ravyn-local
 * RPC over the existing MSG_ID_RPC path. */
-(void)rpcSLSGetCursorPosition:(PortMessage *)msg {
    NSPoint pos = [input pointerPos];
    struct { struct wsRPCBase base; double x, y; } reply;
    reply.base.code = kSLSGetCursorPosition;
    reply.base.len = 16;
    reply.x = pos.x;
    reply.y = pos.y;
    [self sendInlineData:&reply length:sizeof(reply) withCode:MSG_ID_RPC toPort:msg->descriptor.name];
}

-(void)rpcWindowCreate:(PortMessage *)msg {
    struct wsRPCSimple reply = { {kWSWindowCreate, 4}, kWSErrorFailure, 0, 0, 0 };

    if(msg->len == sizeof(struct wsRPCWindow)) {
        struct wsRPCWindow *data = (struct wsRPCWindow*)msg->data;
        WSAppRecord *app = WSAppForMessage(apps, msg);

        if(app != nil) {
            if([self windowCreate:data forApp:app] != 0)
                reply.val1 = kWSErrorSuccess;
        } else {
            NSLog(@"No matching app for rpcWindowCreate! %s %u", msg->bundleID, msg->pid);
        }
    }
    [self sendInlineData:&reply length:sizeof(reply) withCode:MSG_ID_RPC toPort:msg->descriptor.name];
}

-(void)rpcWindowModifyState:(PortMessage *)msg {
    struct wsRPCSimple reply = { {kWSWindowModifyState, 4}, kWSErrorFailure, 0, 0, 0 };

    if(msg->len == sizeof(struct wsRPCWindow)) {
        struct wsRPCWindow *data = (struct wsRPCWindow*)msg->data;
        WSAppRecord *app = WSAppForMessage(apps, msg);

        if(app != nil) {
            [self windowModify:data forApp:app];
            reply.val1 = kWSErrorSuccess;
        } else {
            NSLog(@"No matching app for rpcWindowModifyState! %s %u", msg->bundleID, msg->pid);
        }
    }
    [self sendInlineData:&reply length:sizeof(reply) withCode:MSG_ID_RPC toPort:msg->descriptor.name];
}

-(void)rpcWindowDestroy:(PortMessage *)msg {
    if(msg->len == sizeof(struct wsRPCWindow)) {
        struct wsRPCWindow *data = (struct wsRPCWindow*)msg->data;
        WSAppRecord *app = WSAppForMessage(apps, msg);

        if(app != nil) {
            WSWindowRecord *winrec = [app removeWindowWithID:data->windowID];
            [self removeWindowFromAllLevels:winrec];
        } else {
            NSLog(@"No matching app for rpcWindowDestroy! %s %u", msg->bundleID, msg->pid);
        }
    }
}

/* App management. If a window number is included (and found), make it the active
 * window. If not, just activate the app and let it choose a window. Dock calls this
 * with window = 0 to activate a running app, and with a windowID to restore a
 * miniaturized window.
 */
-(void)rpcApplicationActivate:(PortMessage *)msg {
    struct wsRPCWindow *data = (struct wsRPCWindow *)msg->data;
    const char *bundleID = (const char *)((msg->data)+sizeof(struct wsRPCWindow));
    WSAppRecord *app = [apps objectForKey:[NSString stringWithCString:bundleID]];

    if(app != nil) {
        WSAppRecord *oldApp = curApp;
        WSWindowRecord *winrec = [app windowWithID:data->windowID];
        if(winrec != nil)
            winrec.state = winrec.prevState; // deminiaturize to previous state 
        else {
            // Dock has called this to activate an app. Check for minimized windows.
            NSArray *wins = [app windows];
            WSWindowRecord *restore = nil;
            BOOL visWindows = NO;
            for(int x = 0; x < [wins count]; ++x) {
                winrec = [wins objectAtIndex:x];
                if(winrec.state != MINIMIZED && winrec.state != HIDDEN && winrec.state != CLOSED) {
                    visWindows = YES;
                    break;
                } else if(winrec.state == MINIMIZED)
                    restore = winrec;
            }
            if(!visWindows) {
                winrec = nil;
                if(restore != nil) {
                    // No visible windows but something is minimized - restore it
                    // Otherwise we activate the app and let it choose one
                    restore.state = restore.prevState;
                    winrec = restore;
                }
            }
        }

        curApp = app;
        [self switchFromApp:oldApp toWindow:winrec];

        // now tell Dock and the app about the window state changes
        if(winrec != nil) {
            data->windowID = winrec.number;
            data->state = winrec.state;
            [self updateClientWindowState:winrec];
        }
        [self notifyDock:data length:sizeof(struct wsRPCWindow) 
                withCode:CODE_WINDOW_STATE forApp:app];
    } else {
        NSLog(@"No matching app for rpcApplicationActivate! %s", msg->bundleID);
    }
}

-(void)receiveMachMessage:(ReceiveMessage *)recv {
    mach_msg_return_t result = mach_msg((mach_msg_header_t *)recv, MACH_RCV_MSG, 0, sizeof(*recv),
        _servicePort, MACH_MSG_TIMEOUT_NONE, MACH_PORT_NULL);
    if(result != MACH_MSG_SUCCESS)
        NSLog(@"mach_msg receive error 0x%x", result);
    else {
        switch(recv->msg.header.msgh_id) {
            case MSG_ID_RPC: { // new style synchronous RPC calls
                mach_port_t reply = MACH_PORT_NULL;
                if(recv->portMsg.msgh_descriptor_count > 0)
                    reply = recv->portMsg.descriptor.name;
                pid_t pid = recv->portMsg.pid;
                NSString *bundleID = nil;
                if(recv->portMsg.bundleID[0] != '\0') {
                    recv->portMsg.bundleID[sizeof(recv->portMsg.bundleID) - 1] = '\0'; // ensure null terminated
                    bundleID = [NSString stringWithCString:recv->portMsg.bundleID];
                } else
                    bundleID = [NSString stringWithFormat:@"unix.%u", pid];
                struct wsRPCBase *base = (struct wsRPCBase *)recv->portMsg.data;

                if(logLevel >= WS_WARNING)
                    NSLog(@"RPC[%@ %u] reply %u data len %u code %u", bundleID, pid, reply, recv->portMsg.len, base->code);
                if(base->len > sizeof(recv->portMsg.data) - sizeof(struct wsRPCBase)) {
                    NSLog(@"RPC[%@ %u] rejected code %u request with oversized data block of %u bytes",
                            base->code, base->len);
                    return;
                }

                switch(base->code) {
                    // Quartz Display Services (CoreGraphics)
                    case kCGMainDisplayID: [self rpcMainDisplayID:&recv->portMsg]; break;
                    case kCGGetOnlineDisplayList: [self rpcGetOnlineDisplayList:&recv->portMsg]; break;
                    case kCGGetActiveDisplayList: [self rpcGetActiveDisplayList:&recv->portMsg]; break;
                    case kCGGetDisplaysWithOpenGLDisplayMask: [self rpcGetDisplaysWithOpenGLDisplayMask:&recv->portMsg];
                                                              break;
                    case kCGGetDisplaysWithPoint: [self rpcGetDisplaysWithPoint:&recv->portMsg]; break;
                    case kCGGetDisplaysWithRect: [self rpcGetDisplaysWithRect:&recv->portMsg]; break;
                    case kCGOpenGLDisplayMaskToDisplayID: [self rpcOpenGLDisplayMaskToDisplayID:&recv->portMsg];
                                                          break;
                    case kCGDisplayIDToOpenGLDisplayMask: [self rpcDisplayIDToOpenGLDisplayMask:&recv->portMsg];
                                                          break;
                    case kCGDisplayCaptureWithOptions: [self rpcDisplayCapture:&recv->portMsg]; break;
                    case kCGDisplayRelease: [self rpcDisplayRelease:&recv->portMsg]; break;
                    case kCGCaptureAllDisplaysWithOptions: [self rpcCaptureAllDisplays:&recv->portMsg]; break;
                    case kCGReleaseAllDisplays: [self rpcReleaseAllDisplays:&recv->portMsg]; break;
                    case kCGDisplayGetDrawingContext: [self rpcDisplayGetDrawingContext:&recv->portMsg]; break;
                    case kCGDisplayCreateImageForRect: [self rpcDisplayCreateImageForRect:&recv->portMsg]; break;
                    case kCGDisplayBounds: [self rpcDisplayBounds:&recv->portMsg]; break;
                    case kCGDisplayStateFlags: [self rpcDisplayStateFlags:&recv->portMsg]; break; 
                    case kCGDisplayMirrorsDisplay: [self rpcDisplayMirrorsDisplay:&recv->portMsg]; break; 
                    case kCGDisplayModelNumber: [self rpcDisplayModelNumber:&recv->portMsg]; break; 
                    case kCGDisplayPrimaryDisplay: [self rpcDisplayPrimaryDisplay:&recv->portMsg]; break; 
                    case kCGDisplayRotation: [self rpcDisplayRotation:&recv->portMsg]; break; 
                    case kCGDisplayScreenSize: [self rpcDisplayScreenSize:&recv->portMsg]; break; 
                    case kCGDisplaySerialNumber: [self rpcDisplaySerialNumber:&recv->portMsg]; break; 
                    case kCGDisplayUnitNumber: [self rpcDisplayUnitNumber:&recv->portMsg]; break; 
                    case kCGDisplayVendorNumber: [self rpcDisplayVendorNumber:&recv->portMsg]; break; 
                    case kCGCompleteDisplayConfiguration: [self rpcCompleteDisplayConfiguration:&recv->portMsg]; break;
                    case kCGRestorePermanentDisplayConfiguration: [self rpcRestorePermanentDisplayConfiguration:&recv->portMsg]; break;
                    case kCGDisplayCopyDisplayMode: [self rpcDisplayCopyDisplayMode:&recv->portMsg]; break;
                    case kCGDisplayCopyAllDisplayModes: [self rpcDisplayCopyAllDisplayModes:&recv->portMsg]; break;
                    case kCGDisplaySetDisplayMode: [self rpcDisplaySetDisplayMode:&recv->portMsg]; break;
                    case kCGSetDisplayTransferByFormula: [self rpcSetDisplayTransferByFormula:&recv->portMsg]; break;
                    case kCGGetDisplayTransferByFormula: [self rpcGetDisplayTransferByFormula:&recv->portMsg]; break;
                    case kCGSetDisplayTransferByTable: [self rpcSetDisplayTransferByTable:&recv->portMsg]; break;
                    case kCGGetDisplayTransferByTable: [self rpcGetDisplayTransferByTable:&recv->portMsg]; break;
                    case kCGSetDisplayTransferByByteTable: [self rpcSetDisplayTransferByByteTable:&recv->portMsg]; break;
                    case kCGDisplayRestoreColorSyncSettings: [self rpcDisplayRestoreColorSyncSettings:&recv->portMsg]; break;
                    case kCGDisplayGammaTableCapacity: [self rpcDisplayGammaTableCapacity:&recv->portMsg]; break;
                    case kCGDisplayHideCursor: [self rpcDisplayHideCursor:&recv->portMsg]; break;
                    case kCGDisplayShowCursor: [self rpcDisplayShowCursor:&recv->portMsg]; break;
                    case kCGDisplayMoveCursorToPoint: [self rpcDisplayMoveCursorToPoint:&recv->portMsg]; break;
                    case kCGAssociateMouseAndMouseCursorPosition: [self rpcAssociateMouseAndMouseCursorPosition:&recv->portMsg]; break;
                    case kCGWarpMouseCursorPosition: [self rpcWarpMouseCursorPosition:&recv->portMsg]; break;
                    case kCGGetLastMouseDelta: [self rpcGetLastMouseDelta:&recv->portMsg]; break;
                    case kSLSGetCursorPosition: [self rpcSLSGetCursorPosition:&recv->portMsg]; break;
                    // Window Management (AppKit)
                    case kWSWindowCreate: [self rpcWindowCreate:&recv->portMsg]; break;
                    case kWSWindowDestroy: [self rpcWindowDestroy:&recv->portMsg]; break;
                    case kWSWindowModifyState: [self rpcWindowModifyState:&recv->portMsg]; break;
                    // App management (Dock)
                    case kWSApplicationActivate: [self rpcApplicationActivate:&recv->portMsg]; break;
                }
                break;
            }
            case MSG_ID_PORT:
            {
                mach_port_t port = recv->portMsg.descriptor.name;
                pid_t pid = recv->portMsg.pid;
                /* Same fallback the RPC branch uses: a bundleless executable
                 * arrives with an empty bundleID and registers as unix.<pid>. */
                NSString *bundleID = (recv->portMsg.bundleID[0] != '\0')
                    ? [NSString stringWithCString:recv->portMsg.bundleID]
                    : [NSString stringWithFormat:@"unix.%u", pid];
                if(logLevel >= WS_INFO)
                    NSLog(@"Port registration received from %@ pid %u for port %u", bundleID, pid, port);
                WSAppRecord *rec = [apps objectForKey:bundleID];
                if(!rec) {
                    rec = [WSAppRecord new];
                    rec.bundleID = bundleID;
                    rec.port = port;
                    if([bundleID isEqualToString:@"com.ravynos.SystemUIServer"] ||
                            [bundleID isEqualToString:@"com.ravynos.Dock"])
                        [rec skipSwitcher:YES];
                }
                rec.pid = pid;
                rec.path = _pathForPID(pid);
                if(port != rec.port && logLevel >= WS_WARNING)
                    NSLog(@"Port registration received for %@ pid %u when already registered (%u -> %u)",
                            rec.bundleID, pid, rec.port, port);
                [apps setObject:rec forKey:bundleID];

                WSAppRecord *dock = [apps objectForKey:@"com.ravynos.Dock"];
                if(dock == nil) {
                    NSLog(@"Cannot notify for new app - is Dock running?");
                } else {
                    Message *msg = WSAllocMessage();
                    msg->header.msgh_remote_port = [dock port];
                    msg->header.msgh_bits = MACH_MSGH_BITS_SET(MACH_MSG_TYPE_COPY_SEND, 0, 0, 0);
                    msg->header.msgh_id = MSG_ID_INLINE;
                    msg->header.msgh_size = sizeof(*msg) - sizeof(mach_msg_trailer_t);
                    msg->code = CODE_APP_LAUNCHED;
                    msg->pid = pid;
                    msg->len = [rec.path length];
                    strncpy(msg->data, [rec.path UTF8String], PATH_MAX);
                    strncpy(msg->bundleID, [bundleID UTF8String], sizeof(msg->bundleID));
                    WSSendMessage(msg, 100);
                }

                [self watchForProcessExit:pid];

                // A newly-launched app becomes the active one
                if(![rec skipSwitcher]) {
                    [self deactivateApp:curApp];
                    curApp = [apps objectForKey:bundleID];
                    [self activateApp:curApp];
                }
                break;
            }
            case MSG_ID_INLINE:
            {
                switch(recv->msg.code) {
                    case CODE_MENU_FOR_APP:
                    {
                        WSAppRecord *app = [apps objectForKey:@"com.ravynos.SystemUIServer"];
                        if(app == nil) {
                            NSLog(@"Cannot install menus for client - is SystemUIServer running?");
                            break;
                        }
                        Message *menuMsg = WSAllocMessage();
                        menuMsg->header.msgh_remote_port = [app port];
                        menuMsg->header.msgh_bits = MACH_MSGH_BITS_SET(MACH_MSG_TYPE_COPY_SEND, 0, 0, 0);
                        menuMsg->header.msgh_id = MSG_ID_INLINE;
                        menuMsg->header.msgh_size = sizeof(*menuMsg) - sizeof(mach_msg_trailer_t);
                        menuMsg->code = recv->msg.code;
                        menuMsg->pid = recv->msg.pid;
                        strncpy(menuMsg->bundleID, recv->msg.bundleID, sizeof(menuMsg->bundleID));
                        memcpy(menuMsg->data, recv->msg.data, recv->msg.len);
                        menuMsg->len = recv->msg.len;
                        WSSendMessage(menuMsg, 100);
                        break;
                    }
                    case CODE_MENU_BAR_TITLES:
                    {
                        /* Z0: compact top-level menu titles, newline-separated,
                         * app name first.  Apple keeps one menu bar for the
                         * active app in SystemUIServer; ravyn draws it here. */
                        if(recv->msg.len > 0) {
                            NSData *barData = [NSData dataWithBytes:recv->msg.data
                                                            length:recv->msg.len];
                            NSString *s = [[NSString alloc] initWithData:barData
                                                    encoding:NSUTF8StringEncoding];
                            NSArray *parts = [s componentsSeparatedByString:@"\n"];
                            _menuBarTitles = [parts copy];
                            _menuBarAppName = ([parts count] > 0) ? [parts objectAtIndex:0] : nil;
                            NSLog(@"Z0-MENUBAR: app=%@ titles=%@", _menuBarAppName, _menuBarTitles);
                        }
                        break;
                    }
                    case CODE_ITEM_CLICKED:
                    {
                        if(curApp == nil) {
                            NSLog(@"Dropping menu click because curApp is nil!");
                            break;
                        }
                        [self sendInlineData:recv->msg.data
                                      length:recv->msg.len
                                    withCode:recv->msg.code
                                      toPort:[curApp port]];

                    }
                    case CODE_ADD_RECENT_ITEM:
                        // FIXME: pass to SystemUIServer
                        break;
                    case CODE_APP_HIDE:
                    {
                        pid_t pid;
                        memcpy(&pid, recv->msg.data, sizeof(int));
                        NSLog(@"CODE_APP_HIDE: pid = %d", pid);
                        // FIXME: pass to SystemUIServer
                        mach_port_t port = 0; // FIXME: get from active app
                        if(port != MACH_PORT_NULL) {
                            Message *activate = WSAllocMessage();
                            activate->header.msgh_remote_port = port;
                            activate->header.msgh_bits = MACH_MSGH_BITS_SET(MACH_MSG_TYPE_COPY_SEND, 0, 0, 0);
                            activate->header.msgh_id = MSG_ID_INLINE;
                            activate->header.msgh_size = sizeof(*activate) - sizeof(mach_msg_trailer_t);
                            activate->code = recv->msg.code;
                            activate->len = 0;
                            WSSendMessage(activate, 100);
                        }
                        break;
                    }
		    case CODE_ADD_STATUS_ITEM:
		    {
			NSData *data = [NSData
			    dataWithBytes:recv->msg.data length:recv->msg.len];
			NSObject *o = nil;
			@try {
			    o = [NSKeyedUnarchiver unarchiveObjectWithData:data];
			}
			@catch(NSException *localException) {
			    NSLog(@"%@",localException);
			}

			if(o == nil || [o isKindOfClass:[NSDictionary class]] == NO ||
			    [(NSDictionary *)o objectForKey:@"StatusItem"] == nil ||
			    [(NSDictionary *)o objectForKey:@"ProcessID"] == nil) {
			    fprintf(stderr, "archiver: bad input\n");
			    break;
			}

                        // FIXME: send to SystemUIServer
			break;
		    }
                    default:
                        NSLog(@"Unhandled WindowServer code %u", recv->msg.code);
                }
                break;
            }
        }
    }
}

// called from our kq watcher thread
- (void)processKernelQueue {
    struct kevent out[128];
    int count = kevent(_kq, NULL, 0, out, 128, NULL);

    for(int i = 0; i < count; ++i) {
        switch(out[i].filter) {
            case EVFILT_PROC:
                if((out[i].fflags & NOTE_EXIT)) {
                    //NSLog(@"PID %lu exited", out[i].ident);
                    WSAppRecord *app = [self findAppByPID:out[i].ident];
                    if(app == nil) {
                        NSLog(@"PID %u exited, but no matching app record", out[i].ident);
                        break;
                    }

                    if(curApp == app) {
                        [self switchApp];
                        if(curApp == app) {
                            curApp = nil; // there was nothing to switch to
                            curWindow = nil;
                        }
                    }

                    [apps removeObjectForKey:app.bundleID];
                    for(int x = 0; x < [[app windows] count]; ++x)
                        [self removeWindowFromAllLevels:[[app windows] objectAtIndex:x]];
                    [app removeAllWindows];

                    WSAppRecord *sysui = [apps objectForKey:@"com.ravynos.SystemUIServer"];
                    if(sysui != nil)
                        notifyAppExited([sysui port], out[i].ident,
                                [app.bundleID UTF8String], [app.path UTF8String]);

                    WSAppRecord *dock = [apps objectForKey:@"com.ravynos.Dock"];
                    if(dock != nil)
                        notifyAppExited([dock port], out[i].ident,
                                [app.bundleID UTF8String], [app.path UTF8String]);
                }
                break;
            default:
                NSLog(@"unknown filter");
        }
    }
}

- (WSWindowRecord *)windowUnderPointer:(NSPoint)pos app:(WSAppRecord **)app {
    // We need to work from foreground (highest level) to background (0) to
    // find the foremost window. Otherwise we might be choosing something
    // that is behind another.

    for(int level = kCGNumReservedWindowLevels - 1; level >= 0; --level) {
        NSArray *wins = _windows[level];
        int count = [wins count];
        for(int i = 0; i < count; ++i) {
            WSWindowRecord *win = [wins objectAtIndex:i];
            if(win.state == HIDDEN || win.state == MINIMIZED || win.state == CLOSED)
                continue;
            if(NSPointInRect(pos, win.frame)) {
                *app = win.app;
                return win;
            }
        }
    }

    return nil;
}

- (BOOL)sendEventToApp:(struct mach_event *)event {
    static BOOL inDrag = NO;
    static WSWindowRecord *dragWindow = nil;
    /* Z0: Apple resizes from the bottom-right grip; track it like a drag. */
    static BOOL inResize = NO;
    static WSWindowRecord *resizeWindow = nil;

    NSPoint pos = NSMakePoint(event->x, event->y);

    /* Any key input goes to active window & app, even if pointer is over something else
     * Otherwise, identify the window (if any) that is under the pointer. Windows on macOS
     * seem to receive mouse and scroll inputs when not the active window.
     */
    WSAppRecord *app = curApp;
    WSWindowRecord *window = nil;
    BOOL inMenuBar = NO;
    if(event->code == NSKeyDown || event->code == NSKeyUp) {
        /* Key events belong to the key window of the active app.  curWindow
         * can be nil at startup: never dereference it blindly.  A24: repair
         * a nil/stale curWindow from the active app's first visible window
         * (same rule as switchFromApp:toWindow:) instead of sending a
         * windowID=0 key event, which AppKit resolves to mainWindow and
         * drops when that is nil too. */
        if(curWindow == nil && curApp != nil) {
            for(int i = 0; i < [[curApp windows] count]; ++i) {
                WSWindowRecord *win = [[curApp windows] objectAtIndex:i];
                if(win.state == HIDDEN || win.state == MINIMIZED || win.state == CLOSED)
                    continue;
                curWindow = win;
                break;
            }
        }
        event->windowID = (curWindow == nil) ? 0 : curWindow.number;
    } else {
        /* A20: the compositor menu bar (drawMenuBarIntoContext:) spans the
         * top 24px of the main display and is not a client window, so
         * windowUnderPointer: finds nothing there and bar clicks were
         * dropped. Route mouse events inside the bar rect (from the
         * display _geometry, titles present) to the active app/window;
         * AppKit maps the click to a title and tracks the menu. */
        inMenuBar = curApp != nil && [_menuBarTitles count] > 0 &&
            pos.x >= NSMinX(_geometry) && pos.x <= NSMaxX(_geometry) &&
            pos.y >= NSMaxY(_geometry) - 24.0 && pos.y <= NSMaxY(_geometry);
        if(inMenuBar) {
            app = curApp;
            window = curWindow;
        } else {
            window = [self windowUnderPointer:pos app:&app];
            /* A20: a press that started in a window (or the menu bar)
             * keeps its drag/up events even when the pointer leaves every
             * window (menu tracking, button drag-out). SkyLight delivers
             * these to the press's app; deliver to the active app instead
             * of dropping them. */
            if(window == nil && curApp != nil &&
               (event->code == NSLeftMouseDragged || event->code == NSLeftMouseUp ||
                event->code == NSRightMouseDragged || event->code == NSRightMouseUp)) {
                app = curApp;
                window = curWindow;
            }
        }
    }

    if(event->code == NSLeftMouseDown || event->code == NSLeftMouseUp) {
        NSLog(@"A13-EVT code=%d pos=(%.1f,%.1f) win=%@ app=%@ bar=%d",
              event->code, event->x, event->y,
              window ? [NSString stringWithFormat:@"%u", window.number] : @"nil",
              [app bundleID], inMenuBar ? 1 : 0);
    }

    NSRect titleFrame = NSZeroRect;
    NSRect resizeFrame = NSZeroRect;
    if(window != nil) {
        titleFrame = window.geometry;
        titleFrame.origin.y += titleFrame.size.height - WSWindowTitleHeight;
        titleFrame.size.height = WSWindowTitleHeight;
        if(window.styleMask & NSResizableWindowMask) {
            /* Apple's Resize handle is the bottom-right ~16pt square. */
            resizeFrame = NSMakeRect(NSMaxX(window.geometry) - 16,
                                     NSMinY(window.geometry), 16, 16);
        }
    }

    // First, check if we want to handle this event ourselves!
    switch(event->code) {
        case NSLeftMouseDragged: {
            // Z0: resize from the bottom-right grip (Apple: frame owned by
            // the client, so request the new size via a state update).
            if(inResize && resizeWindow != nil) {
                double nw=resizeWindow.geometry.size.width + event->dx;
                double nh=resizeWindow.geometry.size.height + event->dy;
                NSLog(@"Z0-RESIZE-DRAG dx=%.1f dy=%.1f %.1fx%.1f -> %.1fx%.1f",
                      event->dx, event->dy, resizeWindow.geometry.size.width,
                      resizeWindow.geometry.size.height, nw, nh);
                [resizeWindow resizeByWidth:nw height:nh];
                [self updateClientWindowState:resizeWindow];
                return YES;
            }
            // We are already dragging a window, so keep at it
            if(inDrag && dragWindow != nil) {
                [dragWindow moveByX:event->dx Y:event->dy];
                [self updateClientWindowState:dragWindow];
                return YES;
            }

            // Are we dragging a window at all?
            if(window == nil && !inMenuBar)
                return YES;

            // Are we dragging the titlebar? (never from the menu bar, and
            // only on titled windows: a borderless popup (menu) window's
            // top strip starting a WS drag swallows the Dragged/Up stream
            // AppKit menu tracking needs - A20 R1.)
            if(!inMenuBar && (window.styleMask & NSTitledWindowMask) &&
               NSPointInRect(pos, titleFrame)) {
                [window moveByX:event->dx Y:event->dy];
                [self updateClientWindowState:window];
                inDrag = YES;
                dragWindow = window;
                return YES;
            }

            // Handled all WS cases - send this to the window!
            break;
        }
        case NSLeftMouseDown: {
            if(window == nil && !inMenuBar)
                return YES;

            // Z0: start a resize when the press lands in the bottom-right grip.
            if(!inMenuBar && !NSEqualRects(resizeFrame, NSZeroRect) && NSPointInRect(pos, resizeFrame)) {
                NSLog(@"Z0-RESIZE-START pos=%.1f,%.1f grip=%@", pos.x, pos.y,
                      NSStringFromRect(resizeFrame));
                inResize = YES;
                resizeWindow = window;
                return YES;
            }

            // Did we click in the titlebar but not a button?
            NSRect noControl = titleFrame;
            noControl.origin.x += NSWindowControlSpacing*3;
            noControl.origin.x += NSWindowControlDiameter*3;
            if(!inMenuBar && (window.styleMask & NSTitledWindowMask) &&
               window.state == NORMAL && NSPointInRect(pos, noControl)) {
                /* A24: a title-bar press on an inactive app's window
                 * activates that app first (Apple click-to-activate),
                 * then starts the drag; previously the drag swallowed
                 * the press and keys kept going to the old active app. */
                if(![app skipSwitcher] && app != curApp) {
                    [self deactivateApp:curApp];
                    curApp = app;
                    curWindow = window;
                    [self activateApp:curApp];
                }
                if(getenv("A24_TRACE") != NULL)
                    NSLog(@"A24-H2F titlebarDown win=%u app=%@ curWin=%u",
                          window.number, app ? [app bundleID] : @"nil",
                          curWindow ? curWindow.number : 0);
                [window moveByX:event->dx Y:event->dy];
                //[self updateClientWindowState:window];
                inDrag = YES;
                dragWindow = window;
                return YES;
            }

            // these are just requests - the client can ignore them, so we don't
            // actually change the window until it sends us a new state message
#if 0
            } else if(NSPointInRect(pos, window.miniButtonRect)) {
                if(window.state != MINIMIZED)
                    window.prevState = window.state;
                else
                    window.prevState = NORMAL;
                window.state = MINIMIZED;
                [self updateClientWindowState:window];

                // Are there other windows active for this app?
                NSArray *wins = [app windows];
                for(int i = 0; i < [wins count]; ++i) {
                    curWindow = [wins objectAtIndex:i];
                    if(curWindow.number != window.number)
                        i = [wins count];
                }
                if(curWindow.number == window.number)
                    curWindow = nil; // app stays active though
            } else {
#endif
                // Handled all WS cases - send this to the window!
                /* A20: a menu-bar press goes to the already-active app;
                 * no deactivate/activate churn (and none from the bar). */
                if(!inMenuBar && ![app skipSwitcher]) {
                    [self deactivateApp:curApp];
                    curApp = app;
                    curWindow = window;
                    [self activateApp:curApp];
                }
#if 0
            }
#endif
            break;
        }
        case NSLeftMouseUp: {
            if(inResize) {
                [self updateClientWindowState:resizeWindow];
                inResize = NO;
                resizeWindow = nil;
                return YES;
            }
            if(inDrag) {
                [self updateClientWindowState:dragWindow];
                inDrag = NO;
                dragWindow = nil;
                return YES;
            }
        }
    }

    if(app == nil) {
        if(getenv("A24_TRACE") != NULL &&
           (event->code == NSKeyDown || event->code == NSKeyUp))
            NSLog(@"A24-H2 keyDropNilApp code=%u keycode=%u winID=%u",
                  event->code, event->keycode, event->windowID);
        return YES;
    }

    /* For key events `window` is nil; preserve the key window's ID set above
     * instead of overwriting it with 0 (the AppKit event lookup needs it). */
    if(window != nil)
        event->windowID = window.number;

    {
        BOOL sent = [self sendInlineData:event
                                  length:sizeof(struct mach_event)
                                withCode:CODE_INPUT_EVENT
                                  toPort:[app port]];
        if(getenv("A24_TRACE") != NULL &&
           (event->code == NSKeyDown || event->code == NSKeyUp))
            NSLog(@"A24-H2 keySend code=%u keycode=%u winID=%u curWin=%u app=%@ pid=%u port=%u sent=%d",
                  event->code, event->keycode, event->windowID,
                  curWindow ? curWindow.number : 0,
                  [app bundleID], [app pid], [app port], sent ? 1 : 0);
        return sent;
    }
}

- (void)updateClientWindowState:(WSWindowRecord *)window {
    struct wsRPCWindow data = {0};
    data.base.code = kWSWindowModifyState;
    data.base.len = sizeof(data) - sizeof(struct wsRPCBase);
    data.windowID = window.number;
    data.x = window.geometry.origin.x;
    data.y = window.geometry.origin.y;
    data.w = window.geometry.size.width;
    data.h = window.geometry.size.height;
    data.style = window.styleMask;
    data.state = window.state;
    // title is ignored - only client can set it

    const char *appKey = [window.shmPath cString];
    char *key = appKey + 1;
    while(*key != '/' && *key != '\0')
        key++;
    int len = key - (appKey + 1);
    key = malloc(len+1);
    memcpy(key, appKey+1, len);
    key[len] = 0;

    WSAppRecord *app = [apps objectForKey:[NSString stringWithCString:key]];
    if(app)
        [self sendInlineData:&data length:sizeof(data) withCode:CODE_WINDOW_STATE toPort:[app port]];
    else
        NSLog(@"Cannot send window state update to app: not found. %@", window);

    // Tell Dock if the window gets minimized or closed so it can manage icons
    if(window.state == MINIMIZED || window.state == CLOSED)
        [self notifyDock:&data length:sizeof(data) withCode:CODE_WINDOW_STATE forApp:app];
}

- (BOOL)notifyDock:(void *)data length:(int)length withCode:(int)code forApp:(WSAppRecord *)app {
    WSAppRecord *dock = [apps objectForKey:@"com.ravynos.Dock"];
    if(dock == nil) {
        if(logLevel >= WS_WARNING)
            NSLog(@"Cannot notify Dock - is it running?");
        return NO;
    }

    Message *msg = WSAllocMessage();
    msg->header.msgh_remote_port = [dock port];
    msg->header.msgh_bits = MACH_MSGH_BITS_SET(MACH_MSG_TYPE_COPY_SEND, 0, 0, 0);
    msg->header.msgh_id = MSG_ID_INLINE;
    msg->header.msgh_size = sizeof(*msg) - sizeof(mach_msg_trailer_t);
    msg->code = code;
    msg->pid = [app pid];
    strncpy(msg->bundleID, [app.bundleID UTF8String], sizeof(msg->bundleID)-1);

    memcpy(msg->data, data, length);
    msg->len = length;

    int ret;
    if((ret = WSSendMessage(msg, 50)) != MACH_MSG_SUCCESS) {
        if(logLevel >= WS_WARNING)
            NSLog(@"Failed to send message to Dock: 0x%x", ret);
        return NO;
    }
    return YES;
}

- (BOOL)sendInlineData:(void *)data length:(int)length withCode:(int)code toPort:(mach_port_t)port {
    Message *msg = WSAllocMessage();
    msg->header.msgh_remote_port = port;
    msg->header.msgh_bits = MACH_MSGH_BITS_SET(MACH_MSG_TYPE_COPY_SEND, 0, 0, 0);
    msg->header.msgh_id = MSG_ID_INLINE;
    msg->header.msgh_size = sizeof(*msg) - sizeof(mach_msg_trailer_t);
    msg->code = code;
    msg->pid = getpid();
    strncpy(msg->bundleID, WINDOWSERVER_SVC_NAME, sizeof(msg->bundleID)-1);

    memcpy(msg->data, data, length);
    msg->len = length;

    int ret;
    if((ret = WSSendMessage(msg, 50)) != MACH_MSG_SUCCESS) {
        if(logLevel >= WS_WARNING)
            NSLog(@"Failed to send message to port %d: 0x%x", port, ret);
        return NO;
    }
    return YES;
}

- (void)watchForProcessExit:(unsigned int)pid {
    struct kevent kev[1];
    EV_SET(kev, pid, EVFILT_PROC, EV_ADD|EV_ONESHOT, NOTE_EXIT, 0, NULL);
    kevent(_kq, kev, 1, NULL, 0, NULL);
}

- (WSAppRecord *)findAppByPID:(unsigned int)pid {
    NSEnumerator *apprecs = [apps objectEnumerator];
    WSAppRecord *app;
    while((app = [apprecs nextObject]) != nil) {
        if(app.pid == pid)
            return app;
    }
    return nil;
}

-(void)deactivateApp:(WSAppRecord *)app {
    if(app == nil)
        return;

    Message *msg = WSAllocMessage();
    struct mach_activation_data data = {0};
    WSAppRecord *sysui = [apps objectForKey:@"com.ravynos.SystemUIServer"];
    if(sysui == nil) {
        NSLog(@"cannot notify for deactivated app - is SystemUIServer running?");
        return;
    }
    msg->header.msgh_remote_port = [sysui port];
    msg->header.msgh_bits = MACH_MSGH_BITS_SET(MACH_MSG_TYPE_COPY_SEND, 0, 0, 0);
    msg->header.msgh_id = MSG_ID_INLINE;
    msg->header.msgh_size = sizeof(*msg) - sizeof(mach_msg_trailer_t);
    msg->code = CODE_ACTIVATION_STATE;
    msg->pid = getpid();
    strncpy(msg->bundleID, [[app bundleID] UTF8String], sizeof(msg->bundleID));
    memcpy(msg->data, &data, sizeof(data)); // window ID
    msg->len = sizeof(data);
    WSSendMessage(msg, 100);
}

-(void)activateApp:(WSAppRecord *)app {
    if(app == nil)
        return;

    Message *msg = WSAllocMessage();
    struct mach_activation_data data = {0, 1};
    WSAppRecord *sysui = [apps objectForKey:@"com.ravynos.SystemUIServer"];
    if(sysui == nil) {
        NSLog(@"cannot notify for activated app - is SystemUIServer running?");
        return;
    }
    msg->header.msgh_remote_port = [sysui port];
    msg->header.msgh_bits = MACH_MSGH_BITS_SET(MACH_MSG_TYPE_COPY_SEND, 0, 0, 0);
    msg->header.msgh_id = MSG_ID_INLINE;
    msg->header.msgh_size = sizeof(*msg) - sizeof(mach_msg_trailer_t);
    msg->code = CODE_ACTIVATION_STATE;
    msg->pid = getpid();
    strncpy(msg->bundleID, [[app bundleID] UTF8String], sizeof(msg->bundleID));
    memcpy(msg->data, &data, sizeof(data));
    msg->len = sizeof(data);
    WSSendMessage(msg, 100);
}

// FIXME: do some visual magic here for the user
- (void)switchApp {
    WSAppRecord *oldApp = curApp;

    WSAppRecord *app;
    NSMutableArray *viableApps = [NSMutableArray new];
    NSArray *list = [apps allValues];
    for(int i = 0; i < [list count]; ++i) {
        WSAppRecord *app = [list objectAtIndex:i];
        if([app skipSwitcher])
            continue;
        [viableApps addObject:app];
    }

    for(int i = 0; i < [viableApps count]; ++i) {
        app = [viableApps objectAtIndex:i];
        if(app == curApp) {
            if(i+1 >= [viableApps count])
                curApp = [viableApps objectAtIndex:0];
            else
                curApp = [viableApps objectAtIndex:1+i];
            break;
        }
    }
    
    [self switchFromApp:oldApp];
}

-(void)switchFromApp:(WSAppRecord *)oldApp toWindow:(WSWindowRecord *)win {
    struct mach_activation_data data = {0};
    if(oldApp != curApp) {
        // Inform the old app that it has become inactive
        [self sendInlineData:&data
                      length:sizeof(data)
                    withCode:CODE_ACTIVATION_STATE
                      toPort:[oldApp port]];

        // Now tell SystemUIServer the app resigned active
        [self deactivateApp:oldApp];
    }

    curWindow = nil;
    if(curApp == nil)
        return;

    if(win != nil)
        curWindow = win;
    else {
        // Find the first non-hidden window for the newly active app
        for(int i = 0; i < [[curApp windows] count]; ++i) {
            WSWindowRecord *win = [[curApp windows] objectAtIndex:i];
            if(win.state == HIDDEN || win.state == MINIMIZED || win.state == CLOSED)
                continue;
            curWindow = win;
            break;
        }
    }

    if(curApp == oldApp)
        return;

    // Inform the now-active app of its status
    data.windowID = (curWindow == nil) ? 0 : curWindow.number;
    data.active = 1;
    [self sendInlineData:&data
                  length:sizeof(data)
                withCode:CODE_ACTIVATION_STATE
                   toPort:[curApp port]];

    // Now tell SystemUIServer the app became active
    [self activateApp:curApp];
}

-(void)switchFromApp:(WSAppRecord *)oldApp {
    [self switchFromApp:oldApp toWindow:nil];
}

-(void)signalQuit {
    [self performLogout:0];
    pid_t pid = fork();
    if(pid == 0)
        execl("/bin/launchctl", "launchctl", "remove", "com.ravynos.WindowServer", NULL);
    else
        waitpid(pid, NULL, 0);
    ready = NO;
}

@end

