#import <AppKit/AppKit.h>
#include <stdio.h>
#include <dlfcn.h>
#include <unistd.h>
#include <sys/wait.h>

extern int SLSMainConnectionID(void);
extern int SLSNewConnection(int, int *);
extern int SLSGetEventPort(int, unsigned int *);
extern void SLSConnectionBarrier(void);
extern int SLSGetWindowBounds(int, unsigned int, void *);
extern int SLSMoveWindow(int, unsigned int, const void *);
extern int SLSSetWindowAlpha(int, unsigned int, float);
extern int SLSGetWindowEventMask(int, unsigned int, unsigned int *);
extern int CGSNewConnection(int, int *);
extern void w3_mark(const char *);

static int g_clicked;
@interface ClickTarget : NSObject
@end
@implementation ClickTarget
- (void)onClick:(id)sender { (void)sender; fprintf(stderr, "HELLO-CLICKED\n"); g_clicked = 1; }
@end

static void mark(const char *s) { fprintf(stderr, "MARK %s\n", s); fflush(stderr); w3_mark(s); }

int main(void) {
    @autoreleasepool {
        mark("phase-start");
        int cid = SLSMainConnectionID();
        fprintf(stderr, "HELLO2 maincid=%d\n", cid);
        mark("direct-SLSNewConnection-begin");
        int cid2 = -1; int kr = SLSNewConnection(0, &cid2);
        fprintf(stderr, "HELLO2 SLSNewConnection kr=%d cid=%d\n", kr, cid2);
        mark("direct-SLSNewConnection-end");
        mark("direct-CGSNewConnection-begin");
        int cid3 = -1; kr = CGSNewConnection(0, &cid3);
        fprintf(stderr, "HELLO2 CGSNewConnection kr=%d cid=%d\n", kr, cid3);
        mark("direct-CGSNewConnection-end");
        mark("direct-SLSGetEventPort-begin");
        unsigned int eport = 0; kr = SLSGetEventPort(cid, &eport);
        fprintf(stderr, "HELLO2 SLSGetEventPort kr=%d port=%u\n", kr, eport);
        mark("direct-SLSGetEventPort-end");
        mark("sharedApp-begin");
        [NSApplication sharedApplication];
        [NSApp setActivationPolicy:NSApplicationActivationPolicyRegular];
        mark("sharedApp-end");
        ClickTarget *target = [[ClickTarget alloc] init];
        mark("menu-begin");
        NSMenu *mainMenu = [[NSMenu alloc] initWithTitle:@""];
        NSMenuItem *appItem = [[NSMenuItem alloc] init];
        NSMenu *appMenu = [[NSMenu alloc] initWithTitle:@"Hello"];
        [appMenu addItemWithTitle:@"About Hello" action:@selector(onClick:) keyEquivalent:@""];
        [appMenu addItemWithTitle:@"Quit Hello" action:@selector(terminate:) keyEquivalent:@"q"];
        [appItem setSubmenu:appMenu];
        [mainMenu addItem:appItem];
        NSMenuItem *fileItem = [[NSMenuItem alloc] init];
        NSMenu *fileMenu = [[NSMenu alloc] initWithTitle:@"File"];
        NSMenuItem *probeItem = [fileMenu addItemWithTitle:@"Probe Item" action:@selector(onClick:) keyEquivalent:@""];
        [probeItem setTarget:target];
        [fileItem setSubmenu:fileMenu];
        [mainMenu addItem:fileItem];
        [NSApp setMainMenu:mainMenu];
        mark("menu-end");
        mark("window1-A-begin");
        NSRect rect = NSMakeRect(200, 200, 420, 320);
        NSWindow *win = [[NSWindow alloc] initWithContentRect:rect
            styleMask:(NSWindowStyleMaskTitled | NSWindowStyleMaskClosable | NSWindowStyleMaskMiniaturizable | NSWindowStyleMaskResizable)
            backing:NSBackingStoreBuffered defer:NO];
        mark("window1-A-alloc-end");
        [win setTitle:@"SkyLight Probe2 A"];
        mark("window1-A-title-end");
        NSButton *button = [[NSButton alloc] initWithFrame:NSMakeRect(150, 130, 120, 40)];
        [button setTitle:@"Click Me"];
        [button setTarget:target];
        [button setAction:@selector(onClick:)];
        [[win contentView] addSubview:button];
        mark("window1-A-subview-end");
        [NSApp activateIgnoringOtherApps:YES];
        mark("window1-A-activate-end");
        [win makeKeyAndOrderFront:nil];
        mark("window1-A-orderfront-end");
        [[NSRunLoop mainRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.5]];
        mark("window1-A-end");
        unsigned int wid = (unsigned int)[win windowNumber];
        fprintf(stderr, "HELLO2 windowA wid=%u frame=%.0f,%.0f,%.0f,%.0f\n", wid,
            [win frame].origin.x, [win frame].origin.y, [win frame].size.width, [win frame].size.height);
        mark("direct-SLSConnectionBarrier-begin");
        SLSConnectionBarrier();
        mark("direct-SLSConnectionBarrier-end");
        mark("direct-SLSGetWindowBounds-begin");
        double bounds[4] = {-1,-1,-1,-1}; kr = SLSGetWindowBounds(cid, wid, bounds);
        fprintf(stderr, "HELLO2 SLSGetWindowBounds kr=%d %.1f %.1f %.1f %.1f\n", kr, bounds[0], bounds[1], bounds[2], bounds[3]);
        mark("direct-SLSGetWindowBounds-end");
        mark("direct-SLSMoveWindow-begin");
        double pt[2] = {210, 210}; kr = SLSMoveWindow(cid, wid, pt);
        fprintf(stderr, "HELLO2 SLSMoveWindow kr=%d frame=%.0f,%.0f\n", kr, [win frame].origin.x, [win frame].origin.y);
        mark("direct-SLSMoveWindow-end");
        mark("direct-SLSSetWindowAlpha-begin");
        kr = SLSSetWindowAlpha(cid, wid, 0.5f);
        fprintf(stderr, "HELLO2 SLSSetWindowAlpha kr=%d\n", kr);
        mark("direct-SLSSetWindowAlpha-end");
        mark("direct-SLSGetWindowEventMask-begin");
        unsigned int emask = 0xdeadbeef; kr = SLSGetWindowEventMask(cid, wid, &emask);
        fprintf(stderr, "HELLO2 SLSGetWindowEventMask kr=%d mask=0x%x\n", kr, emask);
        mark("direct-SLSGetWindowEventMask-end");
        mark("direct-SLSSetWindowTitle-begin");
        {
            void *sky0 = dlopen("/System/Library/PrivateFrameworks/SkyLight.framework/SkyLight", RTLD_LAZY);
            typedef int (*setwintitle_fn)(int, unsigned int, const void *);
            setwintitle_fn st = sky0 ? (setwintitle_fn)dlsym(sky0, "SLSSetWindowTitle") : NULL;
            if (st) { kr = st(cid, wid, (const void *)@"DirectTitle"); fprintf(stderr, "HELLO2 SLSSetWindowTitle kr=%d\n", kr); }
            else fprintf(stderr, "HELLO2 SLSSetWindowTitle dlsym NULL\n");
        }
        mark("direct-SLSSetWindowTitle-end");
        mark("resize-draw-begin");
        [win setFrame:NSMakeRect(220, 220, 440, 340) display:YES];
        [[win contentView] setNeedsDisplay:YES];
        [[NSRunLoop mainRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.4]];
        mark("resize-draw-end");
        mark("window2-B-begin");
        NSWindow *win2 = [[NSWindow alloc] initWithContentRect:NSMakeRect(50, 60, 300, 200)
            styleMask:(NSWindowStyleMaskTitled | NSWindowStyleMaskClosable)
            backing:NSBackingStoreBuffered defer:NO];
        [win2 setTitle:@"SkyLight Probe2 B"];
        mark("window2-B-title-end");
        [win2 makeKeyAndOrderFront:nil];
        mark("window2-B-orderfront-end");
        [[NSRunLoop mainRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.4]];
        mark("window2-B-end");
        fprintf(stderr, "HELLO2 windowB wid=%u frame=%.0f,%.0f,%.0f,%.0f\n", (unsigned)[win2 windowNumber],
            [win2 frame].origin.x, [win2 frame].origin.y, [win2 frame].size.width, [win2 frame].size.height);
        NSPoint center = NSMakePoint(NSMidX([button frame]), NSMidY([button frame]));
        NSTimeInterval ts = [NSDate timeIntervalSinceReferenceDate];
        NSEvent *down = [NSEvent mouseEventWithType:NSEventTypeLeftMouseDown
            location:center modifierFlags:0 timestamp:ts
            windowNumber:wid context:nil eventNumber:1 clickCount:1 pressure:1];
        NSEvent *up = [NSEvent mouseEventWithType:NSEventTypeLeftMouseUp
            location:center modifierFlags:0 timestamp:ts + 0.05
            windowNumber:wid context:nil eventNumber:2 clickCount:1 pressure:0];
        [NSApp sendEvent:down];
        [[NSRunLoop mainRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.2]];
        [NSApp sendEvent:up];
        NSDate *until = [NSDate dateWithTimeIntervalSinceNow:6.0];
        while (!g_clicked && [[NSDate date] compare:until] == NSOrderedAscending) {
            [[NSRunLoop mainRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.1]];
        }
        fprintf(stderr, "HELLO2 done clicked=%d\n", g_clicked);
        mark("setmenubars-experiments-begin");
        void *sky = dlopen("/System/Library/PrivateFrameworks/SkyLight.framework/SkyLight", RTLD_LAZY);
        if (sky) {
            typedef int (*setmb_fn)(int, unsigned int *, int);
            typedef int (*setmb2_fn)(int, int, unsigned int *);
            unsigned int arr[2] = {wid, wid};
            struct { const char *name; int which; } tests[] = {
                {"SLSSetMenuBars(cid,&wid,1)", 0}, {"SLSSetMenuBars(cid,1,&wid)", 1},
                {"SLSSetMenuBars(cid,&wid,0)", 2}, {"SLSSetMenuBars(cid,NULL,0)", 3},
                {"CGSSetMenuBars(cid,&wid,1)", 4}, {"CGSSetMenuBars(cid,1,&wid)", 5},
            };
            for (int ti = 0; ti < 6; ti++) {
                setmb_fn f = (setmb_fn)dlsym(sky, ti < 4 ? "SLSSetMenuBars" : "CGSSetMenuBars");
                if (!f) { fprintf(stderr, "HELLO2 %s dlsym NULL\n", tests[ti].name); continue; }
                pid_t pid = fork();
                if (pid == 0) {
                    int r;
                    if (tests[ti].which == 1 || tests[ti].which == 5) r = ((setmb2_fn)f)(cid, 1, arr);
                    else if (tests[ti].which == 3) r = f(cid, NULL, 0);
                    else if (tests[ti].which == 2) r = f(cid, arr, 0);
                    else r = f(cid, arr, 1);
                    fprintf(stderr, "HELLO2 CHILD %s kr=%d\n", tests[ti].name, r); fflush(stderr); _exit(r == 0 ? 0 : 3);
                }
                int st = 0; waitpid(pid, &st, 0);
                fprintf(stderr, "HELLO2 %s child status=0x%x exited=%d code=%d signaled=%d sig=%d\n", tests[ti].name, st, WIFEXITED(st), WIFEXITED(st) ? WEXITSTATUS(st) : -1, WIFSIGNALED(st), WIFSIGNALED(st) ? WTERMSIG(st) : -1);
                fflush(stderr);
            }
            {
                typedef int (*setmb1_fn)(int, const void *);
                setmb1_fn f1 = (setmb1_fn)dlsym(sky, "SLSSetMenuBars");
                CFTypeRef widsArr = CFArrayCreate(NULL, (const void **)&arr, 1, NULL);
                pid_t pid = fork();
                if (pid == 0) { int r = f1(cid, widsArr); fprintf(stderr, "HELLO2 CHILD SLSSetMenuBars(cid,CFArray) kr=%d\n", r); fflush(stderr); _exit(r == 0 ? 0 : 3); }
                int st = 0; waitpid(pid, &st, 0);
                fprintf(stderr, "HELLO2 SLSSetMenuBars(cid,CFArray) child status=0x%x exited=%d code=%d signaled=%d sig=%d\n", st, WIFEXITED(st), WIFEXITED(st) ? WEXITSTATUS(st) : -1, WIFSIGNALED(st), WIFSIGNALED(st) ? WTERMSIG(st) : -1);
                fflush(stderr);
                pid = fork();
                if (pid == 0) { int r = ((setmb_fn)f1)(cid, (unsigned int *)widsArr, 0); fprintf(stderr, "HELLO2 CHILD SLSSetMenuBars(cid,CFArray,0) kr=%d\n", r); fflush(stderr); _exit(r == 0 ? 0 : 3); }
                st = 0; waitpid(pid, &st, 0);
                fprintf(stderr, "HELLO2 SLSSetMenuBars(cid,CFArray,0) child status=0x%x exited=%d code=%d signaled=%d sig=%d\n", st, WIFEXITED(st), WIFEXITED(st) ? WEXITSTATUS(st) : -1, WIFSIGNALED(st), WIFSIGNALED(st) ? WTERMSIG(st) : -1);
                fflush(stderr);
                pid = fork();
                if (pid == 0) { int r = f1(cid, (const void *)arr); fprintf(stderr, "HELLO2 CHILD SLSSetMenuBars(cid,widArrayPtr)2arg kr=%d\n", r); fflush(stderr); _exit(r == 0 ? 0 : 3); }
                st = 0; waitpid(pid, &st, 0);
                fprintf(stderr, "HELLO2 SLSSetMenuBars(cid,widArrayPtr)2arg child status=0x%x exited=%d code=%d signaled=%d sig=%d\n", st, WIFEXITED(st), WIFEXITED(st) ? WEXITSTATUS(st) : -1, WIFSIGNALED(st), WIFSIGNALED(st) ? WTERMSIG(st) : -1);
                fflush(stderr);
            }
            {
                typedef int (*setmb_fn2)(int, void *, void *);
                typedef int (*setmb_fn4)(int, unsigned int, void *, int);
                setmb_fn f = (setmb_fn)dlsym(sky, "SLSSetMenuBars");
                void *ptrs[1] = { (void *)(uintptr_t)wid };
                CFTypeRef cfarr = CFArrayCreate(NULL, (const void **)ptrs, 1, NULL);
                int cnt = 1;
                struct { const char *name; int which; } more[] = {
                    {"SLSSetMenuBars(cid,widArr,&cnt)", 0},
                    {"SLSSetMenuBars(cid,CFArrayProper,0)", 1},
                    {"SLSSetMenuBars(cid,1,widArr,1)", 2},
                    {"SLSSetMenuBars(cid,CFArrayProper,&cnt)", 3},
                };
                for (int ti = 0; ti < 4; ti++) {
                    pid_t pid = fork();
                    if (pid == 0) {
                        int r = -99;
                        if (more[ti].which == 0) r = ((setmb_fn2)f)(cid, arr, &cnt);
                        else if (more[ti].which == 1) r = f(cid, (unsigned int *)cfarr, 0);
                        else if (more[ti].which == 2) r = ((setmb_fn4)f)(cid, 1, arr, 1);
                        else r = ((setmb_fn2)f)(cid, (void *)cfarr, &cnt);
                        fprintf(stderr, "HELLO2 CHILD %s kr=%d\n", more[ti].name, r); fflush(stderr); _exit(r == 0 ? 0 : 3);
                    }
                    int st = 0; waitpid(pid, &st, 0);
                    fprintf(stderr, "HELLO2 %s child status=0x%x exited=%d code=%d signaled=%d sig=%d\n", more[ti].name, st, WIFEXITED(st), WIFEXITED(st) ? WEXITSTATUS(st) : -1, WIFSIGNALED(st), WIFSIGNALED(st) ? WTERMSIG(st) : -1);
                    fflush(stderr);
                }
            }
            mark("flush-experiments-begin");
            typedef int (*flush4_fn)(int, unsigned int, void *, double, double, double, double);
            flush4_fn ff = (flush4_fn)dlsym(sky, "SLSFlushWindow");
            if (ff) {
                pid_t pid = fork();
                if (pid == 0) { int r = ff(cid, wid, NULL, 220, 220, 440, 340); fprintf(stderr, "HELLO2 CHILD SLSFlushWindow(cid,wid,NULL,rect) kr=%d\n", r); fflush(stderr); _exit(r == 0 ? 0 : 3); }
                int st = 0; waitpid(pid, &st, 0);
                fprintf(stderr, "HELLO2 SLSFlushWindow child status=0x%x exited=%d code=%d signaled=%d sig=%d\n", st, WIFEXITED(st), WIFEXITED(st) ? WEXITSTATUS(st) : -1, WIFSIGNALED(st), WIFSIGNALED(st) ? WTERMSIG(st) : -1);
            }
            typedef int (*flush2_fn)(int, unsigned int);
            flush2_fn fg = (flush2_fn)dlsym(sky, "CGSFlushWindow");
            if (fg) {
                pid_t pid = fork();
                if (pid == 0) { int r = fg(cid, wid); fprintf(stderr, "HELLO2 CHILD CGSFlushWindow(cid,wid) kr=%d\n", r); fflush(stderr); _exit(r == 0 ? 0 : 3); }
                int st = 0; waitpid(pid, &st, 0);
                fprintf(stderr, "HELLO2 CGSFlushWindow child status=0x%x exited=%d code=%d signaled=%d sig=%d\n", st, WIFEXITED(st), WIFEXITED(st) ? WEXITSTATUS(st) : -1, WIFSIGNALED(st), WIFSIGNALED(st) ? WTERMSIG(st) : -1);
            }
            mark("flush-experiments-end");
        }
        mark("setmenubars-experiments-end");
        [win orderOut:nil];
        [win2 orderOut:nil];
        return g_clicked ? 0 : 2;
    }
}
