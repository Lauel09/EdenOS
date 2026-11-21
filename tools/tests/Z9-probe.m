/*
 * Z9-probe.m -- DIAGNOSTIC ONLY (not the gated "unmodified binary" test).
 *
 * Built on the HOST with Apple's SDK/toolchain for x86_64.  Two modes:
 *   runtime : print ObjC-runtime metadata for NSDraggingManager / NSDisplay on
 *             the host and in the guest, so a cross-lane request can name the
 *             exact classes, selectors and type encodings Apple uses.
 *   nodrag  : install a no-op +[NSDraggingManager draggingManager] at runtime,
 *             then create the same green Cocoa window as Y9-host-appkit.m.
 *             This bypasses NSDisplay.m:110 to expose the NEXT blocker after
 *             NSWindow.m:332 without touching any ravyn source file.
 * No ravyn headers, no ravyn SDK.
 */
#import <AppKit/AppKit.h>
#import <objc/runtime.h>
#import <objc/message.h>
#include <stdio.h>
#include <string.h>

@interface Z9ColoredView : NSView
@end
@implementation Z9ColoredView
- (void)drawRect:(NSRect)dirtyRect
{
    [[NSColor greenColor] setFill];
    NSRectFill(dirtyRect);
}
@end

@interface Z9StubDraggingManager : NSObject
@end
@implementation Z9StubDraggingManager
- (void)registerWindow:(NSWindow *)window dragTypes:(NSArray *)types
{
    (void)window; (void)types;
    printf("Z9P:registerWindow called (stub)\n"); fflush(stdout);
}
- (void)unregisterWindow:(NSWindow *)window { (void)window; }
@end

static id z9_stub_manager(id self, SEL cmd)
{
    (void)self; (void)cmd;
    static id mgr;
    if (!mgr) mgr = [Z9StubDraggingManager new];
    printf("Z9P:stub manager=%p\n", mgr); fflush(stdout);
    return mgr;
}

static void z9_runtime_probe(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    printf("Z9P:runtime-begin\n");
    Class c = objc_getClass("NSDraggingManager");
    printf("Z9P:draggingClass=%s\n", c ? "present" : "MISSING");
    if (c) {
        Method cm = class_getClassMethod(c, sel_registerName("draggingManager"));
        printf("Z9P:+draggingManager=%s type=%s\n",
               cm ? "present" : "MISSING", cm ? method_getTypeEncoding(cm) : "-");
        Method im = class_getInstanceMethod(c, sel_registerName("registerWindow:dragTypes:"));
        printf("Z9P:-registerWindow:dragTypes:=%s type=%s\n",
               im ? "present" : "MISSING", im ? method_getTypeEncoding(im) : "-");
    }
    Class dc = objc_getClass("NSDisplay");
    printf("Z9P:displayClass=%s\n", dc ? "present" : "MISSING");
    if (dc) {
        Method dm = class_getInstanceMethod(dc, sel_registerName("draggingManager"));
        printf("Z9P:NSDisplay-draggingManager=%s type=%s\n",
               dm ? "present" : "MISSING", dm ? method_getTypeEncoding(dm) : "-");
        id d = ((id (*)(id, SEL))objc_msgSend)(dc, sel_registerName("currentDisplay"));
        printf("Z9P:currentDisplay=%p class=%s\n", d,
               d ? class_getName(object_getClass(d)) : "nil");
    }
    printf("Z9P:runtime-done\n");
}

static void z9_nodrag_app(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    Class c = objc_getClass("NSDraggingManager");
    Class meta = c ? objc_getMetaClass("NSDraggingManager") : Nil;
    if (!meta) {
        printf("Z9P:NODRAG-CANNOT-INSTALL: NSDraggingManager missing\n");
        fflush(stdout);
        return;
    }
    IMP old = method_getImplementation(class_getClassMethod(c, sel_registerName("draggingManager")));
    IMP now = class_replaceMethod(meta, sel_registerName("draggingManager"),
                                  (IMP)z9_stub_manager, "@@:");
    printf("Z9P:swizzle old=%p new=%p\n", old, now); fflush(stdout);

    @autoreleasepool {
        printf("Z9P:app-begin\n"); fflush(stdout);
        NSApplication *app = [NSApplication sharedApplication];
        printf("Z9P:app-instance=%p\n", app); fflush(stdout);
        /* Inline the delegate so this stays a single-file diagnostic. */
        NSRect frame = NSMakeRect(450, 300, 300, 200);
        NSWindow *w = [[NSWindow alloc] initWithContentRect:frame
                                                  styleMask:NSWindowStyleMaskTitled
                                                    backing:NSBackingStoreBuffered
                                                       defer:NO];
        printf("Z9P:window-alloc=%p\n", w); fflush(stdout);
        if (!w) {
            /* Honest diagnostic: never claim a window that was not created. */
            printf("Z9P:WINDOW-NIL (initWithContentRect returned nil)\n");
        } else {
            Z9ColoredView *v = [[Z9ColoredView alloc] initWithFrame:NSMakeRect(0, 0, 300, 200)];
            [w setContentView:v];
            [w makeKeyAndOrderFront:nil];
            [w display];
            printf("Z9P:WINDOW-OK\n");
        }
        fflush(stdout);
        [NSApp terminate:nil];
        printf("Z9P:app-done\n"); fflush(stdout);
    }
}

int main(int argc, char **argv)
{
    const char *mode = argc > 1 ? argv[1] : "runtime";
    if (strcmp(mode, "nodrag") == 0)
        z9_nodrag_app();
    else
        z9_runtime_probe();
    return 0;
}
