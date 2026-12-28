/* SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 *
 * Live probe for #410: an AppKit window with Close, Zoom, three list rows and
 * a toolbar button. Each click appends a line to /tmp/issue410-events.log and
 * the window/control screen geometry is rewritten to /tmp/issue410-geom.
 */
#import <AppKit/AppKit.h>
#import <Foundation/Foundation.h>
#include <eden/HarmonyMetrics.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static FILE *gLog;
static void log_event(const char *fmt, ...) {
    if (gLog == NULL) return;
    va_list ap;
    va_start(ap, fmt);
    vfprintf(gLog, fmt, ap);
    va_end(ap);
    fflush(gLog);
}

@interface ProbeWindow : NSWindow
@end

@implementation ProbeWindow
- (void)zoom:(id)sender {
    [super zoom:sender];
    log_event("ZOOM zoomed=%d\n", [self isZoomed] ? 1 : 0);
}
- (void)performClose:(id)sender {
    log_event("CLOSE_CLICK\n");
    [super performClose:sender];
}
@end

@interface DragView : NSView
@end

@implementation DragView
- (void)logPoint:(const char *)kind event:(NSEvent *)event {
    NSScreen *screen = [NSScreen mainScreen];
    NSRect sf = (screen != nil) ? [screen frame] : NSMakeRect(0, 0, 1280, 800);
    NSRect wf = [[self window] frame];
    NSPoint loc = [event locationInWindow];
    log_event("%s %.2f %.2f\n", kind, wf.origin.x + loc.x,
              sf.size.height - (wf.origin.y + loc.y));
}
- (void)mouseDown:(NSEvent *)event {
    [self logPoint:"DRAG_DOWN" event:event];
}
- (void)mouseDragged:(NSEvent *)event {
    [self logPoint:"DRAG" event:event];
}
- (void)mouseUp:(NSEvent *)event {
    [self logPoint:"DRAG_UP" event:event];
}
@end

@interface ProbeDelegate : NSObject <NSApplicationDelegate, NSWindowDelegate, NSToolbarDelegate> {
    ProbeWindow *_window;
    DragView *_dragView;
    NSButton *_row1, *_row2, *_row3, *_toolbarButton;
    NSToolbar *_toolbar;
    NSToolbarItem *_toolbarItem;
}
- (void)start;
- (void)rowClicked:(NSButton *)sender;
- (void)toolbarClicked:(id)sender;
- (void)scheduleGeometry;
@end

@implementation ProbeDelegate

static void write_point(FILE *f, const char *key, NSView *view, NSWindow *win, double screenH) {
    NSRect base = [view bounds];
    double bx = base.origin.x + base.size.width * 0.5;
    double by = base.origin.y + base.size.height * 0.5;
    for (NSView *v = view; v != nil; v = [v superview]) {
        NSRect fr = [v frame];
        bx += fr.origin.x;
        by += fr.origin.y;
    }
    NSRect frame = [win frame];
    double cx = frame.origin.x + bx;
    double cy = screenH - (frame.origin.y + by);
    fprintf(f, "%s %.1f %.1f\n", key, cx, cy);
}

- (void)writeGeometry {
    if (_window == nil) return;
    NSScreen *screen = [NSScreen mainScreen];
    NSRect sf = (screen != nil) ? [screen frame] : NSMakeRect(0, 0, 1280, 800);
    NSRect wf = [_window frame];
    double screenH = sf.size.height;
    char tmp[128];
    snprintf(tmp, sizeof(tmp), "/tmp/issue410-geom.%d", (int)getpid());
    FILE *f = fopen(tmp, "w");
    if (f == NULL) return;
    double topX = wf.origin.x;
    double topY = screenH - (wf.origin.y + wf.size.height);
    fprintf(f, "screen %.1f %.1f\n", sf.size.width, screenH);
    fprintf(f, "win %.1f %.1f %.1f %.1f\n", topX, topY, wf.size.width, wf.size.height);
    double ctrl = HM_CSD_CONTROL_SIZE_PT * 0.5;
    double closeX = topX + HM_CSD_CONTROL_INSET_PT + ctrl;
    double zoomX = topX + HM_CSD_CONTROL_INSET_PT + 2.0 * (HM_CSD_CONTROL_SIZE_PT +
                 HM_CSD_CONTROL_GAP_PT) + ctrl;
    double ctrlY = topY + HM_CSD_TITLEBAR_HEIGHT_PT * 0.5;
    fprintf(f, "close %.1f %.1f\n", closeX, ctrlY);
    fprintf(f, "zoom %.1f %.1f\n", zoomX, ctrlY);
    write_point(f, "row1", _row1, _window, screenH);
    write_point(f, "row2", _row2, _window, screenH);
    write_point(f, "row3", _row3, _window, screenH);
    write_point(f, "tool", _toolbarButton, _window, screenH);
    write_point(f, "drag", _dragView, _window, screenH);
    fclose(f);
    rename(tmp, "/tmp/issue410-geom");
}

- (void)scheduleGeometry {
    [NSObject cancelPreviousPerformRequestsWithTarget:self
                                             selector:@selector(writeGeometry)
                                               object:nil];
    [self performSelector:@selector(writeGeometry) withObject:nil afterDelay:0.12];
}

- (void)start {
    gLog = fopen("/tmp/issue410-events.log", "a");
    NSRect content = NSMakeRect(0, 0, 520, 320);
    _window = [[ProbeWindow alloc] initWithContentRect:content
                                             styleMask:(NSWindowStyleMaskTitled |
                                                        NSWindowStyleMaskClosable |
                                                        NSWindowStyleMaskResizable |
                                                        NSWindowStyleMaskMiniaturizable)
                                               backing:NSBackingStoreBuffered
                                                 defer:NO];
    [_window setTitle:@"Issue410 Probe"];
    [_window setDelegate:self];
    [_window setFrameOrigin:NSMakePoint(240, 260)];

    NSView *cv = [_window contentView];
    _row1 = [[NSButton alloc] initWithFrame:NSMakeRect(40, 210, 440, 34)];
    _row2 = [[NSButton alloc] initWithFrame:NSMakeRect(40, 160, 440, 34)];
    _row3 = [[NSButton alloc] initWithFrame:NSMakeRect(40, 110, 440, 34)];
    NSButton *rows[3] = { _row1, _row2, _row3 };
    for (int i = 0; i < 3; i++) {
        [rows[i] setTitle:[NSString stringWithFormat:@"List Row %d", i + 1]];
        [rows[i] setTag:i + 1];
        [rows[i] setTarget:self];
        [rows[i] setAction:@selector(rowClicked:)];
        [cv addSubview:rows[i]];
    }

    _dragView = [[DragView alloc] initWithFrame:NSMakeRect(40, 30, 440, 50)];
    [cv addSubview:_dragView];

    _toolbar = [[NSToolbar alloc] initWithIdentifier:@"org.edenos.issue410.toolbar"];
    _toolbarButton = [[NSButton alloc] initWithFrame:NSMakeRect(0, 0, 96, 26)];
    [_toolbarButton setTitle:@"Tool"];
    [_toolbarButton setTarget:self];
    [_toolbarButton setAction:@selector(toolbarClicked:)];
    _toolbarItem = [[NSToolbarItem alloc] initWithItemIdentifier:@"tool"];
    [_toolbarItem setLabel:@"Tool"];
    [_toolbarItem setView:_toolbarButton];
    [_window setToolbar:_toolbar];
    [_toolbar setDelegate:self];

    [NSApp activateIgnoringOtherApps:YES];
    [_window makeKeyAndOrderFront:nil];
    [self writeGeometry];
    int fd = open("/tmp/issue410-ready", O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd >= 0) { write(fd, "ready\n", 6); close(fd); }
    log_event("STARTED window=%p\n", _window);
}

- (void)rowClicked:(NSButton *)sender {
    log_event("ROW %ld\n", (long)[sender tag]);
}

- (void)toolbarClicked:(id)sender {
    (void)sender;
    log_event("TOOLBAR\n");
}

- (void)windowWillClose:(NSNotification *)note {
    (void)note;
    log_event("CLOSED\n");
}

- (void)windowDidResize:(NSNotification *)note {
    (void)note;
    [self scheduleGeometry];
}

- (void)windowDidMove:(NSNotification *)note {
    (void)note;
    [self scheduleGeometry];
}

- (NSArray *)toolbarDefaultItemIdentifiers:(NSToolbar *)toolbar {
    (void)toolbar;
    return [NSArray arrayWithObject:@"tool"];
}

- (NSArray *)toolbarAllowedItemIdentifiers:(NSToolbar *)toolbar {
    (void)toolbar;
    return [NSArray arrayWithObject:@"tool"];
}

- (NSToolbarItem *)toolbar:(NSToolbar *)toolbar
     itemForItemIdentifier:(NSToolbarItemIdentifier)identifier
 willBeInsertedIntoToolbar:(BOOL)flag {
    (void)toolbar;
    (void)flag;
    if ([identifier isEqualToString:@"tool"]) return _toolbarItem;
    return nil;
}

- (BOOL)applicationShouldTerminateAfterLastWindowClosed:(NSApplication *)sender {
    (void)sender;
    return YES;
}

@end

int main(int argc, const char *argv[]) {
    (void)argc;
    (void)argv;
    @autoreleasepool {
        NSApplication *app = [NSApplication sharedApplication];
        [app setActivationPolicy:NSApplicationActivationPolicyRegular];
        ProbeDelegate *delegate = [[ProbeDelegate alloc] init];
        [app setDelegate:delegate];
        [delegate start];
        [app run];
    }
    return 0;
}
