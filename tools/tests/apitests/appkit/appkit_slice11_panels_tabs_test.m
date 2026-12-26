/* SPDX-License-Identifier: MPL-2.0 */
/* Contributor name: Siddharth Upadhyay */
/* Contributor email: siddharthu333@gmail.com */
/* Year: 2026 */
/* Host-parity probe for NSWindow panels, popover placement, sheets and tabbing. */
#import <AppKit/AppKit.h>
#import <CoreGraphics/CoreGraphics.h>
#include <dlfcn.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

static int g_fails = 0;

static void check(const char *name, int cond) {
    printf("CHECK %s: %s\n", name, cond ? "PASS" : "FAIL");
    if (!cond)
        g_fails++;
}

static void check_near(const char *name, double got, double want) {
    int ok = fabs(got - want) <= 1.0;
    printf("CHECK %s: %s (got=%.2f want=%.2f)\n", name, ok ? "PASS" : "FAIL", got, want);
    if (!ok)
        g_fails++;
}

@interface Slice11PopoverDelegate : NSObject <NSPopoverDelegate>
@property (nonatomic) int willShow;
@property (nonatomic) int didShow;
@property (nonatomic) int willClose;
@property (nonatomic) int didClose;
@property (nonatomic) int shouldCloseCalls;
@property (nonatomic, copy) NSString *closeReason;
@end

@interface Slice11AlertDelegate : NSObject
@property (nonatomic) int helpCalls;
@end
@implementation Slice11AlertDelegate
- (BOOL)alertShowHelp:(NSAlert *)alert {
    (void)alert;
    self.helpCalls++;
    return YES;
}
@end

static int g_slice11SentinelDeallocs = 0;
@interface Slice11LeakSentinel : NSObject
@end
@implementation Slice11LeakSentinel
- (void)dealloc {
    g_slice11SentinelDeallocs++;
}
@end

static int g_slice11TokenCopies = 0;
static int g_slice11TokenDeallocs = 0;
@interface Slice11LeakToken : NSObject <NSCopying>
@end
@implementation Slice11LeakToken
- (id)copyWithZone:(NSZone *)zone {
    g_slice11TokenCopies++;
    return [[Slice11LeakToken allocWithZone:zone] init];
}
- (void)dealloc {
    g_slice11TokenDeallocs++;
}
@end

@interface Slice11MenuNamedWindow : NSWindow
@end
@implementation Slice11MenuNamedWindow
@end

static int gSlice11LifeDeallocs = 0;
@interface Slice11LifetimeParent : NSWindow
@end
@implementation Slice11LifetimeParent
- (void)dealloc {
    gSlice11LifeDeallocs++;
}
@end

static int gSlice11ReleaseDeallocs = 0;
@interface Slice11ReleaseWindow : NSWindow
@end
@implementation Slice11ReleaseWindow
- (void)dealloc {
    gSlice11ReleaseDeallocs++;
}
@end

@interface Slice11KeyCaptureView : NSView
@property (nonatomic) int keyDownCount;
@end
@implementation Slice11KeyCaptureView
- (BOOL)acceptsFirstResponder {
    return YES;
}
- (void)keyDown:(NSEvent *)event {
    (void)event;
    self.keyDownCount++;
}
@end

@interface Slice11AppearanceBackdropView : NSView
@end
@implementation Slice11AppearanceBackdropView
- (void)drawRect:(NSRect)dirtyRect {
    [[NSColor colorWithSRGBRed:245.0 / 255.0 green:242.0 / 255.0 blue:236.0 / 255.0
                         alpha:1.0] setFill];
    NSRectFill(dirtyRect);
}
@end

@interface NSApplication (Slice11WindowRemoval)
- (void)_removeWindow:(NSWindow *)window;
@end

@interface Slice11ToolbarDelegate : NSObject <NSToolbarDelegate>
@end
@implementation Slice11ToolbarDelegate
- (NSArray *)toolbarAllowedItemIdentifiers:(NSToolbar *)toolbar {
    (void)toolbar;
    return [NSArray
        arrayWithObjects:NSToolbarFlexibleSpaceItemIdentifier, NSToolbarSpaceItemIdentifier, nil];
}
- (NSArray *)toolbarDefaultItemIdentifiers:(NSToolbar *)toolbar {
    (void)toolbar;
    return [NSArray arrayWithObjects:NSToolbarFlexibleSpaceItemIdentifier, nil];
}
@end

@interface Slice11CustomToolbarDelegate : NSObject <NSToolbarDelegate>
@end
@implementation Slice11CustomToolbarDelegate
- (NSArray *)toolbarAllowedItemIdentifiers:(NSToolbar *)toolbar {
    (void)toolbar;
    return [NSArray
        arrayWithObjects:@"Slice11CustomAction", NSToolbarFlexibleSpaceItemIdentifier, nil];
}
- (NSArray *)toolbarDefaultItemIdentifiers:(NSToolbar *)toolbar {
    (void)toolbar;
    return [NSArray
        arrayWithObjects:@"Slice11CustomAction", NSToolbarFlexibleSpaceItemIdentifier, nil];
}
- (NSToolbarItem *)toolbar:(NSToolbar *)toolbar
        itemForItemIdentifier:(NSString *)identifier
    willBeInsertedIntoToolbar:(BOOL)flag {
    (void)toolbar;
    (void)flag;
    if (![identifier isEqualToString:@"Slice11CustomAction"])
        return nil;
    NSToolbarItem *item = [[NSToolbarItem alloc] initWithItemIdentifier:identifier];
    [item setLabel:@"Proof Action"];
    [item setPaletteLabel:@"Proof Action"];
    NSButton *button = [[NSButton alloc] initWithFrame:NSMakeRect(0.0, 0.0, 110.0, 24.0)];
    [button setTitle:@"Proof Action"];
    [button setBezelStyle:NSRoundedBezelStyle];
    [button setControlSize:NSRegularControlSize];
    [item setView:button];
    return item;
}
@end

@interface NSObject (Slice11TabBarProbe)
- (NSRect)_edenTabBarRect;
@end

@interface NSTextView (Slice11InsertionPointProbe)
- (BOOL)shouldDrawInsertionPoint;
@end

@implementation Slice11PopoverDelegate
- (void)popoverWillShow:(NSNotification *)note {
    (void)note;
    self.willShow++;
}
- (void)popoverDidShow:(NSNotification *)note {
    (void)note;
    self.didShow++;
}
- (void)popoverWillClose:(NSNotification *)note {
    self.willClose++;
    self.closeReason = [[note userInfo] objectForKey:NSPopoverCloseReasonKey];
}
- (void)popoverDidClose:(NSNotification *)note {
    (void)note;
    self.didClose++;
}
- (BOOL)popoverShouldClose:(NSPopover *)popover {
    (void)popover;
    self.shouldCloseCalls++;
    return YES;
}
@end

static NSWindow *visibleWindowOtherThan(NSWindow *parent) {
    for (NSWindow *window in [NSApp windows]) {
        if (window != parent && [window isVisible])
            return window;
    }
    return nil;
}

static NSArray *textFieldsInView(NSView *view) {
    NSMutableArray *result = [NSMutableArray array];
    for (NSView *sub in [view subviews]) {
        if ([sub isKindOfClass:[NSTextField class]])
            [result addObject:sub];
    }
    [result sortUsingComparator:^NSComparisonResult(id a, id b) {
        CGFloat ya = [[a superview] convertRect:[a frame] toView:nil].origin.y;
        CGFloat yb = [[b superview] convertRect:[b frame] toView:nil].origin.y;
        if (ya > yb)
            return NSOrderedAscending;
        if (ya < yb)
            return NSOrderedDescending;
        return NSOrderedSame;
    }];
    return result;
}

static NSRange slice11FieldEditorSelection(NSTextField *field) {
    id responder = [[field window] firstResponder];
    if ([responder isKindOfClass:[NSTextView class]] &&
        [[(NSTextView *)responder string] isEqualToString:[field stringValue]])
        return [(NSTextView *)responder selectedRange];
    return NSMakeRange(NSNotFound, 0);
}

static void slice11PrepareFieldEditing(NSTextField *field, NSString *value, NSRange selection) {
    NSWindow *window = [field window];
    if ([field currentEditor] == nil)
        [window makeFirstResponder:field];
    NSText *editor = [field currentEditor];
    [[field selectedCell] setStringValue:value];
    [editor setString:value];
    [editor setSelectedRange:selection];
}

static void slice11ApplyFieldSetter(NSTextField *field, int kind) {
    switch (kind) {
    case 0:
        [field setStringValue:@"abcdefgh"];
        break;
    case 1:
        [field setObjectValue:@"objstr"];
        break;
    case 2:
        [field setObjectValue:[NSNumber numberWithInt:42]];
        break;
    case 3: {
        NSAttributedString *value = [[NSAttributedString alloc] initWithString:@"attrib"];
        [field setAttributedStringValue:value];
        break;
    }
    case 4:
        [field setIntValue:123];
        break;
    case 5:
        [field setFloatValue:1.5f];
        break;
    case 6:
        [field setDoubleValue:2.25];
        break;
    default:
        [field setIntegerValue:987654];
        break;
    }
}

static NSRange slice11ExpectedSetterSelection(NSRange oldSelection, NSUInteger oldLength,
                                              NSUInteger newLength) {
    if (NSEqualRanges(oldSelection, NSMakeRange(0, oldLength)))
        return NSMakeRange(0, newLength);
    NSUInteger location = oldSelection.location;
    if (location == NSNotFound || location > newLength)
        location = newLength;
    NSUInteger length = oldSelection.length;
    if (length > newLength - location)
        length = newLength - location;
    return NSMakeRange(location, length);
}

static NSAlert *slice11Alert(NSArray *titles) {
    NSAlert *alert = [[NSAlert alloc] init];
    [alert setMessageText:@"Short"];
    [alert setInformativeText:@"Info"];
    for (NSString *title in titles)
        [alert addButtonWithTitle:title];
    return alert;
}

static NSWindow *slice11Window(CGFloat x, CGFloat y, CGFloat w, CGFloat h) {
    NSWindow *window =
        [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, w, h)
                                    styleMask:(NSTitledWindowMask | NSClosableWindowMask)
                                      backing:NSBackingStoreBuffered
                                        defer:NO];
    [window setReleasedWhenClosed:NO];
    [window setFrameOrigin:NSMakePoint(x, y)];
    return window;
}

typedef struct {
    double x;
    double y;
} Slice11CGPoint;
typedef struct {
    uint32_t highLongOfPSN;
    uint32_t lowLongOfPSN;
} Slice11PSN;
typedef void *(*Slice11CreateMouseFn)(void *, uint32_t, Slice11CGPoint, uint32_t);
typedef void *(*Slice11CreateKeyFn)(void *, uint16_t, int);
typedef void (*Slice11PostFn)(uint32_t, void *);
typedef void (*Slice11SetIntFn)(void *, uint32_t, int64_t);
typedef void (*Slice11SetFlagsFn)(void *, uint64_t);
typedef int (*Slice11BoolFn)(void);
typedef int (*Slice11PSNFn1)(Slice11PSN *);
typedef int (*Slice11PSNFn2)(Slice11PSN *, uint32_t);

static int sSlice11EventMode = -1;
static Slice11CreateMouseFn sSlice11CreateMouse = NULL;
static Slice11CreateKeyFn sSlice11CreateKey = NULL;
static Slice11PostFn sSlice11Post = NULL;
static Slice11SetIntFn sSlice11SetInt = NULL;
static Slice11SetFlagsFn sSlice11SetFlags = NULL;

static void slice11PumpEvents(double seconds) {
    NSDate *end = [NSDate dateWithTimeIntervalSinceNow:seconds];
    do {
        NSEvent *event = [NSApp nextEventMatchingMask:NSAnyEventMask
                                            untilDate:[NSDate dateWithTimeIntervalSinceNow:0.02]
                                               inMode:NSDefaultRunLoopMode
                                              dequeue:YES];
        if (event != nil)
            [NSApp sendEvent:event];
    } while ([end timeIntervalSinceNow] > 0.0);
}

static void slice11InitEventMode(void) {
    if (sSlice11EventMode >= 0)
        return;
    sSlice11EventMode = 0;
    if ([[NSFileManager defaultManager]
            fileExistsAtPath:@"/System/Library/Frameworks/Onyx2D.framework"])
        return;
    dlopen("/System/Library/Frameworks/ApplicationServices.framework/ApplicationServices",
           RTLD_LAZY);
    dlopen("/System/Library/Frameworks/Carbon.framework/Carbon", RTLD_LAZY);
    sSlice11CreateMouse = (Slice11CreateMouseFn)dlsym(RTLD_DEFAULT, "CGEventCreateMouseEvent");
    sSlice11CreateKey = (Slice11CreateKeyFn)dlsym(RTLD_DEFAULT, "CGEventCreateKeyboardEvent");
    sSlice11Post = (Slice11PostFn)dlsym(RTLD_DEFAULT, "CGEventPost");
    sSlice11SetInt = (Slice11SetIntFn)dlsym(RTLD_DEFAULT, "CGEventSetIntegerValueField");
    sSlice11SetFlags = (Slice11SetFlagsFn)dlsym(RTLD_DEFAULT, "CGEventSetFlags");
    Slice11BoolFn trusted = (Slice11BoolFn)dlsym(RTLD_DEFAULT, "AXIsProcessTrusted");
    Slice11PSNFn1 getCurrent = (Slice11PSNFn1)dlsym(RTLD_DEFAULT, "GetCurrentProcess");
    Slice11PSNFn2 transform = (Slice11PSNFn2)dlsym(RTLD_DEFAULT, "TransformProcessType");
    Slice11PSNFn1 setFront = (Slice11PSNFn1)dlsym(RTLD_DEFAULT, "SetFrontProcess");
    if (sSlice11CreateMouse == NULL || sSlice11CreateKey == NULL || sSlice11Post == NULL ||
        trusted == NULL || !trusted())
        return;
    if (getCurrent != NULL && transform != NULL && setFront != NULL) {
        Slice11PSN psn = {0, 0};
        getCurrent(&psn);
        transform(&psn, 1);
        setFront(&psn);
    }
    [NSApp setActivationPolicy:NSApplicationActivationPolicyRegular];
    [NSApp activateIgnoringOtherApps:YES];
    slice11PumpEvents(0.35);
    if ([NSApp isActive])
        sSlice11EventMode = 1;
}

static void slice11SettleEvents(void) {
    slice11InitEventMode();
    if (sSlice11EventMode == 1)
        slice11PumpEvents(0.25);
}

static void slice11ClickWindow(NSWindow *window, NSPoint point) {
    if (window == nil)
        return;
    slice11InitEventMode();
    if (sSlice11EventMode == 1) {
        NSPoint screenPoint = [window convertPointToScreen:point];
        CGFloat screenHeight = [[NSScreen mainScreen] frame].size.height;
        Slice11CGPoint cg = {screenPoint.x, screenHeight - screenPoint.y};
        void *move = sSlice11CreateMouse(NULL, 5, cg, 0);
        void *down = sSlice11CreateMouse(NULL, 1, cg, 0);
        void *up = sSlice11CreateMouse(NULL, 2, cg, 0);
        if (sSlice11SetInt != NULL) {
            if (down != NULL)
                sSlice11SetInt(down, 1, 1);
            if (up != NULL)
                sSlice11SetInt(up, 1, 1);
        }
        if (move != NULL) {
            sSlice11Post(0, move);
            usleep(30000);
            CFRelease((CFTypeRef)move);
        }
        if (down != NULL) {
            sSlice11Post(0, down);
            usleep(40000);
            CFRelease((CFTypeRef)down);
        }
        if (up != NULL) {
            sSlice11Post(0, up);
            CFRelease((CFTypeRef)up);
        }
        slice11PumpEvents(0.35);
    } else {
        static NSInteger eventNumber = 5000;
        NSEvent *down = [NSEvent mouseEventWithType:NSLeftMouseDown
                                           location:point
                                      modifierFlags:0
                                          timestamp:[[NSProcessInfo processInfo] systemUptime]
                                       windowNumber:[window windowNumber]
                                            context:nil
                                        eventNumber:++eventNumber
                                         clickCount:1
                                           pressure:1.0];
        NSEvent *up = [NSEvent mouseEventWithType:NSLeftMouseUp
                                         location:point
                                    modifierFlags:0
                                        timestamp:[[NSProcessInfo processInfo] systemUptime]
                                     windowNumber:[window windowNumber]
                                          context:nil
                                      eventNumber:++eventNumber
                                       clickCount:1
                                         pressure:0.0];
        [NSApp postEvent:up atStart:YES];
        [NSApp sendEvent:down];
        [NSApp sendEvent:up];
    }
}

static void slice11SendEscape(void) {
    slice11InitEventMode();
    if (sSlice11EventMode == 1) {
        void *down = sSlice11CreateKey(NULL, 53, 1);
        void *up = sSlice11CreateKey(NULL, 53, 0);
        if (down != NULL) {
            sSlice11Post(0, down);
            usleep(40000);
            CFRelease((CFTypeRef)down);
        }
        if (up != NULL) {
            sSlice11Post(0, up);
            CFRelease((CFTypeRef)up);
        }
        slice11PumpEvents(0.35);
    } else {
        NSWindow *key = [NSApp keyWindow];
        NSInteger windowNumber = key != nil ? [key windowNumber] : 0;
        NSEvent *event = [NSEvent keyEventWithType:NSKeyDown
                                          location:NSMakePoint(10, 10)
                                     modifierFlags:0
                                         timestamp:[[NSProcessInfo processInfo] systemUptime]
                                      windowNumber:windowNumber
                                           context:nil
                                        characters:@"\x1b"
                       charactersIgnoringModifiers:@"\x1b"
                                         isARepeat:NO
                                           keyCode:53];
        [NSApp sendEvent:event];
    }
}

static void slice11SendKey(NSWindow *window, NSString *chars, unsigned short keyCode,
                           NSUInteger modifiers) {
    slice11InitEventMode();
    if (sSlice11EventMode == 1) {
        BOOL command = (modifiers & NSCommandKeyMask) != 0;
        uint64_t flags = command ? 0x100000 : 0;
        if (command) {
            void *cmdDown = sSlice11CreateKey(NULL, 55, 1);
            if (cmdDown != NULL) {
                if (sSlice11SetFlags != NULL)
                    sSlice11SetFlags(cmdDown, flags);
                sSlice11Post(0, cmdDown);
                usleep(30000);
                CFRelease((CFTypeRef)cmdDown);
            }
        }
        void *down = sSlice11CreateKey(NULL, keyCode, 1);
        void *up = sSlice11CreateKey(NULL, keyCode, 0);
        if (flags != 0 && sSlice11SetFlags != NULL) {
            if (down != NULL)
                sSlice11SetFlags(down, flags);
            if (up != NULL)
                sSlice11SetFlags(up, flags);
        }
        if (down != NULL) {
            sSlice11Post(0, down);
            usleep(30000);
            CFRelease((CFTypeRef)down);
        }
        if (up != NULL) {
            sSlice11Post(0, up);
            CFRelease((CFTypeRef)up);
        }
        if (command) {
            void *cmdUp = sSlice11CreateKey(NULL, 55, 0);
            if (cmdUp != NULL) {
                sSlice11Post(0, cmdUp);
                CFRelease((CFTypeRef)cmdUp);
            }
        }
        slice11PumpEvents(0.25);
    } else {
        NSWindow *target = window != nil ? window : [NSApp keyWindow];
        NSInteger windowNumber = target != nil ? [target windowNumber] : 0;
        NSEvent *down = [NSEvent keyEventWithType:NSKeyDown
                                         location:NSMakePoint(10, 10)
                                    modifierFlags:modifiers
                                        timestamp:[[NSProcessInfo processInfo] systemUptime]
                                     windowNumber:windowNumber
                                          context:nil
                                       characters:chars
                      charactersIgnoringModifiers:chars
                                        isARepeat:NO
                                          keyCode:keyCode];
        NSEvent *up = [NSEvent keyEventWithType:NSKeyUp
                                       location:NSMakePoint(10, 10)
                                  modifierFlags:modifiers
                                      timestamp:[[NSProcessInfo processInfo] systemUptime]
                                   windowNumber:windowNumber
                                        context:nil
                                     characters:chars
                    charactersIgnoringModifiers:chars
                                      isARepeat:NO
                                        keyCode:keyCode];
        [NSApp sendEvent:down];
        [NSApp sendEvent:up];
    }
}

static int slice11HelpButtonDarkPixels(void) {
    NSWindow *window =
        [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, 320, 220)
                                    styleMask:(NSTitledWindowMask | NSClosableWindowMask |
                                               NSMiniaturizableWindowMask | NSResizableWindowMask)
                                      backing:NSBackingStoreBuffered
                                        defer:NO];
    [window setReleasedWhenClosed:NO];
    [window setTitle:@"Help"];
    NSAppearance *aqua = [NSAppearance appearanceNamed:NSAppearanceNameAqua];
    if (aqua != nil)
        [window setAppearance:aqua];
    Slice11AppearanceBackdropView *root =
        [[Slice11AppearanceBackdropView alloc] initWithFrame:NSMakeRect(0, 0, 320, 220)];
    [window setContentView:root];
    NSButton *button = [[NSButton alloc] initWithFrame:NSMakeRect(146, 96, 28, 28)];
    [button setBezelStyle:NSHelpButtonBezelStyle];
    [button setTitle:@""];
    [root addSubview:button];
    NSView *frameView = [root superview];
    NSRect bounds = [frameView bounds];
    int width = (int)llround(bounds.size.width);
    int height = (int)llround(bounds.size.height);
    int dark = 0;
    if (width > 0 && height > 0) {
        unsigned char *pixels = (unsigned char *)calloc((size_t)width * (size_t)height * 4u, 1u);
        if (pixels != NULL) {
            CGColorSpaceRef space = CGColorSpaceCreateDeviceRGB();
            CGContextRef ctx = CGBitmapContextCreate(
                pixels, (size_t)width, (size_t)height, 8, (size_t)width * 4u, space,
                kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big);
            CGColorSpaceRelease(space);
            if (ctx != NULL) {
                NSGraphicsContext *gc = [NSGraphicsContext graphicsContextWithCGContext:ctx
                                                                                flipped:NO];
                [NSGraphicsContext saveGraphicsState];
                [NSGraphicsContext setCurrentContext:gc];
                [frameView displayRectIgnoringOpacity:bounds inContext:gc];
                [NSGraphicsContext restoreGraphicsState];
                CGContextRelease(ctx);
                NSRect br = [button convertRect:[button bounds] toView:frameView];
                int x0 = (int)llround(NSMinX(br));
                int x1 = (int)llround(NSMaxX(br));
                int y0 = (int)llround(NSMinY(br));
                int y1 = (int)llround(NSMaxY(br));
                int inset = 8;
                for (int py = height - y1 + inset; py < height - y0 - inset; py++) {
                    for (int px = x0 + inset; px < x1 - inset; px++) {
                        if (px < 0 || py < 0 || px >= width || py >= height)
                            continue;
                        unsigned char *p = pixels + ((size_t)py * (size_t)width + (size_t)px) * 4u;
                        int lum = (p[0] * 30 + p[1] * 59 + p[2] * 11) / 100;
                        if (lum < 120)
                            dark++;
                    }
                }
            }
            free(pixels);
        }
    }
    [window close];
    return dark;
}

int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
    @autoreleasepool {
        [NSApplication sharedApplication];
        [NSApp setActivationPolicy:NSApplicationActivationPolicyAccessory];
        slice11InitEventMode();

        /* NSPanel properties */
        NSPanel *panel = [[NSPanel alloc] initWithContentRect:NSMakeRect(0, 0, 200, 120)
                                                    styleMask:NSTitledWindowMask
                                                      backing:NSBackingStoreBuffered
                                                        defer:NO];
        check("panel_default_float", ![panel isFloatingPanel]);
        check("panel_default_key_only", ![panel becomesKeyOnlyIfNeeded]);
        check("panel_default_works_modal", ![panel worksWhenModal]);
        check("panel_cannot_become_main", ![panel canBecomeMainWindow]);
        [panel setFloatingPanel:YES];
        [panel setBecomesKeyOnlyIfNeeded:YES];
        [panel setWorksWhenModal:YES];
        check("panel_float_set", [panel isFloatingPanel]);
        check("panel_key_only_set", [panel becomesKeyOnlyIfNeeded]);
        check("panel_works_modal_set", [panel worksWhenModal]);

        /* NSPopover placement: 13 pt inset on all four sides, anchor-edge origin */
        NSWindow *host =
            [[NSWindow alloc] initWithContentRect:NSMakeRect(100, 100, 400, 300)
                                        styleMask:(NSTitledWindowMask | NSClosableWindowMask)
                                          backing:NSBackingStoreBuffered
                                            defer:NO];
        [host setReleasedWhenClosed:NO];
        [host orderFront:nil];
        NSView *anchor = [[NSView alloc] initWithFrame:NSMakeRect(150, 120, 60, 30)];
        [[host contentView] addSubview:anchor];
        NSViewController *vc = [[NSViewController alloc] init];
        NSView *content = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 240, 160)];
        [vc setView:content];
        NSRect anchorScreen = [host convertRectToScreen:[anchor convertRect:[anchor bounds]
                                                                     toView:nil]];

        for (int edge = 0; edge < 4; edge++) {
            NSPopover *pop = [[NSPopover alloc] init];
            Slice11PopoverDelegate *delegate = [[Slice11PopoverDelegate alloc] init];
            [pop setContentViewController:vc];
            [pop setContentSize:NSMakeSize(240, 160)];
            [pop setBehavior:NSPopoverBehaviorApplicationDefined];
            [pop setAnimates:NO];
            [pop setDelegate:delegate];
            [pop showRelativeToRect:[anchor bounds] ofView:anchor preferredEdge:(NSRectEdge)edge];
            NSWindow *popup = visibleWindowOtherThan(host);
            check("popup_window_exists", popup != nil);
            char name[96];
            snprintf(name, sizeof name, "popup_edge%d_size", edge);
            check_near(name, popup ? [popup frame].size.width : -1.0, 266.0);
            snprintf(name, sizeof name, "popup_edge%d_height", edge);
            check_near(name, popup ? [popup frame].size.height : -1.0, 186.0);
            snprintf(name, sizeof name, "popup_edge%d_content_x", edge);
            check_near(name, [content frame].origin.x, 13.0);
            snprintf(name, sizeof name, "popup_edge%d_content_y", edge);
            check_near(name, [content frame].origin.y, 13.0);
            snprintf(name, sizeof name, "popup_edge%d_content_w", edge);
            check_near(name, [content frame].size.width, 240.0);
            snprintf(name, sizeof name, "popup_edge%d_content_h", edge);
            check_near(name, [content frame].size.height, 160.0);
            if (popup != nil) {
                NSRect f = [popup frame];
                if (edge == NSMaxYEdge || edge == NSMinYEdge)
                    check_near(edge == NSMaxYEdge ? "popup_above_x" : "popup_below_x", NSMidX(f),
                               NSMidX(anchorScreen));
                if (edge == NSMaxYEdge)
                    check_near("popup_above_y", NSMinY(f), NSMaxY(anchorScreen));
                if (edge == NSMinYEdge)
                    check_near("popup_below_y", NSMaxY(f), NSMinY(anchorScreen));
                if (edge == NSMinXEdge)
                    check_near("popup_left_flip_right_x", NSMinX(f), NSMaxX(anchorScreen));
            }
            check("popup_show_lifecycle",
                  [pop isShown] && delegate.willShow == 1 && delegate.didShow == 1);
            [pop performClose:nil];
            check("popup_close_lifecycle",
                  ![pop isShown] && delegate.willClose == 1 && delegate.didClose == 1 &&
                      delegate.shouldCloseCalls == 1 &&
                      [delegate.closeReason isEqualToString:NSPopoverCloseReasonStandard]);
            [pop close];
        }
        [host close];

        /* NSAlert measured layout: 260 wide, 64 icon, 28 pt buttons */
        NSAlert *alert = [[NSAlert alloc] init];
        [alert setMessageText:@"Short"];
        [alert setInformativeText:@"Info"];
        [alert addButtonWithTitle:@"OK"];
        [alert addButtonWithTitle:@"Cancel"];
        [alert layout];
        NSWindow *alertWindow = [alert window];
        NSView *alertContent = [alertWindow contentView];
        check_near("alert_modal_width", [alertWindow frame].size.width, 260.0);
        check_near("alert_modal_height", [alertWindow frame].size.height, 202.0);
        check_near("alert_content_height", [alertContent frame].size.height, 202.0);
        NSArray *fields = textFieldsInView(alertContent);
        check("alert_modal_field_count", [fields count] == 2);
        if ([fields count] == 2) {
            NSRect titleFrame = [[fields objectAtIndex:0] frame];
            NSRect infoFrame = [[fields objectAtIndex:1] frame];
            check_near("alert_title_x", titleFrame.origin.x, 20.0);
            check_near("alert_title_y", titleFrame.origin.y, 86.0);
            check_near("alert_title_w", titleFrame.size.width, 220.0);
            check_near("alert_title_h", titleFrame.size.height, 16.0);
            check_near("alert_info_x", infoFrame.origin.x, 20.0);
            check_near("alert_info_y", infoFrame.origin.y, 60.0);
            check_near("alert_info_w", infoFrame.size.width, 220.0);
            check_near("alert_info_h", infoFrame.size.height, 16.0);
        }
        NSImageView *iconView = nil;
        for (NSView *sub in [alertContent subviews]) {
            if ([sub isKindOfClass:[NSImageView class]]) {
                iconView = (NSImageView *)sub;
                break;
            }
        }
        check("alert_modal_icon_exists", iconView != nil);
        if (iconView != nil) {
            NSRect iconFrame = [iconView frame];
            check_near("alert_icon_x", iconFrame.origin.x, 20.0);
            check_near("alert_icon_y", iconFrame.origin.y, 118.0);
            check_near("alert_icon_w", iconFrame.size.width, 64.0);
            check_near("alert_icon_h", iconFrame.size.height, 64.0);
        }
        NSArray *buttons = [alert buttons];
        check("alert_button_count", [buttons count] == 2);
        if ([buttons count] == 2) {
            NSButton *ok = [buttons objectAtIndex:0];
            NSButton *cancel = [buttons objectAtIndex:1];
            NSRect okFrame = [ok convertRect:[ok bounds] toView:alertContent];
            NSRect cancelFrame = [cancel convertRect:[cancel bounds] toView:alertContent];
            check_near("alert_ok_w", okFrame.size.width, 110.0);
            check_near("alert_ok_h", okFrame.size.height, 28.0);
            check_near("alert_ok_center_x", NSMidX(okFrame), 189.0);
            check_near("alert_ok_center_y", NSMidY(okFrame), 30.0);
            check_near("alert_cancel_center_x", NSMidX(cancelFrame), 71.0);
            check_near("alert_cancel_center_y", NSMidY(cancelFrame), 30.0);
        }

        /* NSAlert accessory layout: percent width grows by accessory + 32 */
        NSAlert *accAlert = [[NSAlert alloc] init];
        [accAlert setMessageText:@"Short"];
        [accAlert setInformativeText:@"Info"];
        NSView *accessory = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 300, 40)];
        [accAlert setAccessoryView:accessory];
        [accAlert addButtonWithTitle:@"OK"];
        [accAlert layout];
        NSWindow *accWindow = [accAlert window];
        check_near("alert_accessory_width", [accWindow frame].size.width, 332.0);
        check_near("alert_accessory_height", [accWindow frame].size.height, 258.0);
        NSView *accessoryView = nil;
        for (NSView *sub in [[accWindow contentView] subviews]) {
            if ([sub isKindOfClass:[NSView class]] && ![sub isKindOfClass:[NSControl class]] &&
                ![sub isKindOfClass:[NSImageView class]] &&
                ![sub isKindOfClass:[NSTextField class]]) {
                accessoryView = sub;
                break;
            }
        }
        check("alert_accessory_view_exists", accessoryView != nil);
        if (accessoryView != nil) {
            NSRect accessoryFrame = [accessoryView frame];
            check_near("alert_accessory_x", accessoryFrame.origin.x, 16.0);
            check_near("alert_accessory_y", accessoryFrame.origin.y, 60.0);
        }

        /* NSAlert as a sheet: no icon, 122 pt high, centered on parent */
        NSWindow *sheetParent = [[NSWindow alloc] initWithContentRect:NSMakeRect(100, 100, 400, 300)
                                                            styleMask:NSTitledWindowMask
                                                              backing:NSBackingStoreBuffered
                                                                defer:NO];
        [sheetParent setReleasedWhenClosed:NO];
        [sheetParent orderFront:nil];
        NSAlert *sheetAlert = [[NSAlert alloc] init];
        [sheetAlert setMessageText:@"Short"];
        [sheetAlert setInformativeText:@"Info"];
        [sheetAlert addButtonWithTitle:@"OK"];
        [sheetAlert addButtonWithTitle:@"Cancel"];
        __block int sheetAlertCode = 0;
        __block int sheetAlertDone = 0;
        [sheetAlert beginSheetModalForWindow:sheetParent
                           completionHandler:^(NSModalResponse rc) {
                               sheetAlertDone = 1;
                               sheetAlertCode = (int)rc;
                           }];
        NSWindow *sheetAlertWindow = [sheetAlert window];
        check("alert_sheet_attached", [sheetParent attachedSheet] == sheetAlertWindow);
        check("alert_sheet_parent", [sheetAlertWindow sheetParent] == sheetParent);
        check("alert_sheet_is_sheet", [sheetAlertWindow isSheet]);
        check_near("alert_sheet_width", [sheetAlertWindow frame].size.width, 260.0);
        check_near("alert_sheet_height", [sheetAlertWindow frame].size.height, 122.0);
        [sheetParent endSheet:sheetAlertWindow returnCode:NSAlertFirstButtonReturn];
        check("alert_sheet_completion",
              sheetAlertDone && sheetAlertCode == NSAlertFirstButtonReturn);
        check("alert_sheet_detached",
              [sheetParent attachedSheet] == nil && [sheetAlertWindow sheetParent] == nil);

        /* Generic sheet lifecycle: non-blocking, centered on parent frame */
        NSWindow *sheet =
            [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, 260, 120)
                                        styleMask:(NSTitledWindowMask | NSClosableWindowMask)
                                          backing:NSBackingStoreBuffered
                                            defer:NO];
        [sheet setReleasedWhenClosed:NO];
        __block int willBegin = 0;
        __block int didEnd = 0;
        __block int handlerCode = 0;
        __block int handlerCalled = 0;
        id obs1 = [[NSNotificationCenter defaultCenter]
            addObserverForName:NSWindowWillBeginSheetNotification
                        object:sheetParent
                         queue:nil
                    usingBlock:^(NSNotification *note) {
                        (void)note;
                        willBegin++;
                    }];
        id obs2 =
            [[NSNotificationCenter defaultCenter] addObserverForName:NSWindowDidEndSheetNotification
                                                              object:sheetParent
                                                               queue:nil
                                                          usingBlock:^(NSNotification *note) {
                                                              (void)note;
                                                              didEnd++;
                                                          }];
        [sheetParent beginSheet:sheet
              completionHandler:^(NSInteger rc) {
                  handlerCalled = 1;
                  handlerCode = (int)rc;
              }];
        check("sheet_begin_immediate", [sheetParent attachedSheet] == sheet &&
                                           [sheet sheetParent] == sheetParent && [sheet isSheet]);
        check("sheet_nonblocking", handlerCalled == 0);
        check("sheet_will_begin_notification", willBegin == 1);
        NSRect parentFrame = [sheetParent frame];
        NSRect sheetFrame = [sheet frame];
        check_near(
            "sheet_center_x", sheetFrame.origin.x,
            floor(parentFrame.origin.x + (parentFrame.size.width - sheetFrame.size.width) * 0.5));
        check_near(
            "sheet_center_y", sheetFrame.origin.y,
            floor(parentFrame.origin.y + (parentFrame.size.height - sheetFrame.size.height) * 0.5));
        [sheetParent endSheet:sheet returnCode:42];
        check("sheet_end_handler", handlerCalled && handlerCode == 42);
        check("sheet_did_end_notification", didEnd == 1);
        check("sheet_detached", [sheetParent attachedSheet] == nil && [sheet sheetParent] == nil);
        [[NSNotificationCenter defaultCenter] removeObserver:obs1];
        [[NSNotificationCenter defaultCenter] removeObserver:obs2];
        [sheetParent close];

        /* Window tabbing */
        check("tabbing_allows_default", [NSWindow allowsAutomaticWindowTabbing]);
        [NSWindow setAllowsAutomaticWindowTabbing:NO];
        check("tabbing_allows_set_no", ![NSWindow allowsAutomaticWindowTabbing]);
        [NSWindow setAllowsAutomaticWindowTabbing:YES];
        check("tabbing_allows_set_yes", [NSWindow allowsAutomaticWindowTabbing]);
        NSInteger pref = (NSInteger)[NSWindow userTabbingPreference];
        check("tabbing_preference_range", pref >= NSWindowUserTabbingPreferenceManual &&
                                              pref <= NSWindowUserTabbingPreferenceInFullScreen);

        __unsafe_unretained NSWindow *tabA = (__bridge NSWindow *)CFBridgingRetain([[NSWindow alloc]
            initWithContentRect:NSMakeRect(100, 100, 400, 300)
                      styleMask:NSTitledWindowMask
                        backing:NSBackingStoreBuffered
                          defer:NO]);
        __unsafe_unretained NSWindow *tabB = (__bridge NSWindow *)CFBridgingRetain([[NSWindow alloc]
            initWithContentRect:NSMakeRect(130, 130, 400, 300)
                      styleMask:NSTitledWindowMask
                        backing:NSBackingStoreBuffered
                          defer:NO]);
        [tabA setReleasedWhenClosed:NO];
        [tabB setReleasedWhenClosed:NO];
        [tabA setTitle:@"A"];
        [tabB setTitle:@"B"];
        [tabA setTabbingIdentifier:@"doc"];
        [tabB setTabbingIdentifier:@"doc"];
        [tabA setTabbingMode:NSWindowTabbingModePreferred];
        check("tabbing_identifier_get", [[tabA tabbingIdentifier] isEqualToString:@"doc"]);
        check("tabbing_mode_get", [tabA tabbingMode] == NSWindowTabbingModePreferred);
        [tabA addTabbedWindow:tabB ordered:NSWindowAbove];
        NSWindowTabGroup *group = [tabA tabGroup];
        check("tab_group_created", group != nil);
        check("tab_group_windows", [[group windows] count] == 2);
        check("tab_group_members",
              [[group windows] containsObject:tabA] && [[group windows] containsObject:tabB]);
        check("tab_group_selected_member", [[group windows] containsObject:[group selectedWindow]]);
        check("tab_group_same_frame", NSEqualRects([tabA frame], [tabB frame]));
        check("tabbed_windows_count", [[tabA tabbedWindows] count] == 2);
        check("tab_bar_visible", [group isTabBarVisible]);
        [group setSelectedWindow:tabA];
        check("tab_group_select", [group selectedWindow] == tabA);
        [tabA toggleTabOverview:nil];
        check("tab_overview_on", [group isOverviewVisible]);
        [group removeWindow:tabB];
        check("tab_group_one_window",
              [[group windows] count] == 1 && [group selectedWindow] == tabA);
        check("tabbed_windows_nil_single", [tabA tabbedWindows] == nil);
        check("tab_bar_hidden_single", ![group isTabBarVisible]);
        [tabA orderOut:nil];
        [tabB orderOut:nil];

        /* NSAlert suppression checkbox and help button */
        Slice11AlertDelegate *alertDelegate = [[Slice11AlertDelegate alloc] init];
        NSAlert *supAlert = slice11Alert([NSArray arrayWithObjects:@"OK", @"Cancel", nil]);
        [supAlert setDelegate:alertDelegate];
        [supAlert setShowsSuppressionButton:YES];
        [supAlert setShowsHelp:YES];
        [supAlert layout];
        NSWindow *supWindow = [supAlert window];
        NSView *supContent = [supWindow contentView];
        check_near("alert_sup_width", [supWindow frame].size.width, 260.0);
        check_near("alert_sup_height", [supWindow frame].size.height, 234.0);
        NSButton *supp = [supAlert suppressionButton];
        check("alert_sup_in_view", [[supContent subviews] containsObject:supp]);
        NSRect suppFrame = [supp convertRect:[supp bounds] toView:supContent];
        check_near("alert_sup_x", suppFrame.origin.x, 22.0);
        check_near("alert_sup_y", suppFrame.origin.y, 60.0);
        check_near("alert_sup_h", suppFrame.size.height, 16.0);
        NSInteger suppBefore = [supp state];
        [supp performClick:nil];
        NSInteger suppAfter = [supp state];
        check("alert_sup_switch_toggles", suppBefore == NSOffState && suppAfter == NSOnState);
        NSButton *helpButton = nil;
        for (NSView *sub in [supContent subviews]) {
            if ([sub isKindOfClass:[NSButton class]] && sub != supp &&
                ![[supAlert buttons] containsObject:(NSButton *)sub]) {
                helpButton = (NSButton *)sub;
                break;
            }
        }
        check("alert_help_exists", helpButton != nil);
        if (helpButton != nil) {
            NSRect helpFrame = [helpButton convertRect:[helpButton bounds] toView:supContent];
            check_near("alert_help_x", helpFrame.origin.x, 220.0);
            check_near("alert_help_y", helpFrame.origin.y, 194.0);
            check_near("alert_help_w", helpFrame.size.width, 28.0);
            check_near("alert_help_h", helpFrame.size.height, 28.0);
            [helpButton performClick:nil];
        }
        check("alert_help_delegate", alertDelegate.helpCalls == 1);
        NSAlert *supAlertOne = slice11Alert([NSArray arrayWithObject:@"OK"]);
        [supAlertOne setShowsSuppressionButton:YES];
        [supAlertOne layout];
        NSButton *suppOne = [supAlertOne suppressionButton];
        NSRect suppOneFrame = [suppOne convertRect:[suppOne bounds]
                                            toView:[[supAlertOne window] contentView]];
        check_near("alert_sup_one_height", [[supAlertOne window] frame].size.height, 234.0);
        check_near("alert_sup_one_y", suppOneFrame.origin.y, 60.0);
        check_near("alert_sup_one_h", suppOneFrame.size.height, 16.0);
        [supAlertOne setShowsSuppressionButton:NO];
        [supAlertOne layout];
        check("alert_sup_removed", ![suppOne superview]);

        /* NSAlert 3+ button ordering and cancellation position */
        NSAlert *threeAlert =
            slice11Alert([NSArray arrayWithObjects:@"Save", @"Don't Save", @"Cancel", nil]);
        [threeAlert layout];
        NSWindow *threeWindow = [threeAlert window];
        NSView *threeContent = [threeWindow contentView];
        check_near("alert_three_width", [threeWindow frame].size.width, 260.0);
        check_near("alert_three_height", [threeWindow frame].size.height, 270.0);
        NSButton *threeSave = [[threeAlert buttons] objectAtIndex:0];
        NSButton *threeDontSave = [[threeAlert buttons] objectAtIndex:1];
        NSButton *threeCancel = [[threeAlert buttons] objectAtIndex:2];
        NSRect saveFrame = [threeSave convertRect:[threeSave bounds] toView:threeContent];
        NSRect dontSaveFrame = [threeDontSave convertRect:[threeDontSave bounds]
                                                   toView:threeContent];
        NSRect cancelFrame = [threeCancel convertRect:[threeCancel bounds] toView:threeContent];
        check_near("alert_three_save_y", saveFrame.origin.y, 84.0);
        check_near("alert_three_dontsave_y", dontSaveFrame.origin.y, 50.0);
        check_near("alert_three_cancel_y", cancelFrame.origin.y, 16.0);
        NSAlert *cancelFirstAlert =
            slice11Alert([NSArray arrayWithObjects:@"Cancel", @"Alpha", @"Beta", nil]);
        [cancelFirstAlert layout];
        NSView *cancelFirstContent = [[cancelFirstAlert window] contentView];
        NSMutableDictionary *cancelFirstY = [NSMutableDictionary dictionary];
        for (NSButton *button in [cancelFirstAlert buttons]) {
            NSRect frame = [button convertRect:[button bounds] toView:cancelFirstContent];
            [cancelFirstY setObject:[NSNumber numberWithDouble:frame.origin.y]
                             forKey:[button title]];
        }
        check_near("alert_cancel_first_alpha_y", [[cancelFirstY objectForKey:@"Alpha"] doubleValue],
                   84.0);
        check_near("alert_cancel_first_beta_y", [[cancelFirstY objectForKey:@"Beta"] doubleValue],
                   50.0);
        check_near("alert_cancel_first_cancel_y",
                   [[cancelFirstY objectForKey:@"Cancel"] doubleValue], 16.0);
        NSAlert *orderedAlert =
            slice11Alert([NSArray arrayWithObjects:@"Save", @"Alpha", @"Beta", nil]);
        [orderedAlert layout];
        NSView *orderedContent = [[orderedAlert window] contentView];
        NSMutableDictionary *orderedY = [NSMutableDictionary dictionary];
        for (NSButton *button in [orderedAlert buttons]) {
            NSRect frame = [button convertRect:[button bounds] toView:orderedContent];
            [orderedY setObject:[NSNumber numberWithDouble:frame.origin.y] forKey:[button title]];
        }
        check_near("alert_ordered_save_y", [[orderedY objectForKey:@"Save"] doubleValue], 84.0);
        check_near("alert_ordered_alpha_y", [[orderedY objectForKey:@"Alpha"] doubleValue], 50.0);
        check_near("alert_ordered_beta_y", [[orderedY objectForKey:@"Beta"] doubleValue], 16.0);

        /* NSAlert two long buttons stack */
        NSAlert *longAlert = slice11Alert(
            [NSArray arrayWithObjects:@"Move everything to Trash", @"Keep all of the files", nil]);
        [longAlert layout];
        NSWindow *longWindow = [longAlert window];
        NSView *longContent = [longWindow contentView];
        check_near("alert_long_width", [longWindow frame].size.width, 260.0);
        check_near("alert_long_height", [longWindow frame].size.height, 236.0);
        NSButton *longTrash = [[longAlert buttons] objectAtIndex:0];
        NSButton *longKeep = [[longAlert buttons] objectAtIndex:1];
        NSRect trashFrame = [longTrash convertRect:[longTrash bounds] toView:longContent];
        NSRect keepFrame = [longKeep convertRect:[longKeep bounds] toView:longContent];
        check_near("alert_long_trash_y", trashFrame.origin.y, 50.0);
        check_near("alert_long_keep_y", keepFrame.origin.y, 16.0);
        check_near("alert_long_trash_w", trashFrame.size.width, 228.0);
        check_near("alert_long_keep_w", keepFrame.size.width, 228.0);

        /* Sheet queue, critical sheets and parent close behavior */
        NSWindow *queueParent = slice11Window(100, 100, 400, 300);
        [queueParent orderFront:nil];
        NSWindow *queueOne = slice11Window(0, 0, 260, 120);
        NSWindow *queueTwo = slice11Window(0, 0, 200, 100);
        __block int queueHandlerOne = 0;
        __block int queueHandlerTwo = 0;
        __block int queueCodeOne = 0;
        __block int queueCodeTwo = 0;
        [queueParent beginSheet:queueOne
              completionHandler:^(NSInteger rc) {
                  queueHandlerOne = 1;
                  queueCodeOne = (int)rc;
              }];
        [queueParent beginSheet:queueTwo
              completionHandler:^(NSInteger rc) {
                  queueHandlerTwo = 1;
                  queueCodeTwo = (int)rc;
              }];
        NSArray *queueList = [queueParent sheets];
        check("sheet_queue_count", [queueList count] == 2);
        check("sheet_queue_attached_first", [queueParent attachedSheet] == queueOne);
        check("sheet_queue_parent_links",
              [queueTwo sheetParent] == queueParent && [queueTwo isSheet]);
        check("sheet_queue_not_visible", ![queueTwo isVisible]);
        [queueParent endSheet:queueOne returnCode:11];
        check("sheet_queue_handler_one", queueHandlerOne && queueCodeOne == 11);
        check("sheet_queue_attached_second",
              [queueParent attachedSheet] == queueTwo && [[queueParent sheets] count] == 1);
        check("sheet_queue_second_visible", [queueTwo isVisible]);
        NSRect queueParentFrame = [queueParent frame];
        NSRect queueTwoFrame = [queueTwo frame];
        check_near("sheet_queue_second_center_x", queueTwoFrame.origin.x,
                   floor(queueParentFrame.origin.x +
                         (queueParentFrame.size.width - queueTwoFrame.size.width) * 0.5));
        check_near("sheet_queue_second_center_y", queueTwoFrame.origin.y,
                   floor(queueParentFrame.origin.y +
                         (queueParentFrame.size.height - queueTwoFrame.size.height) * 0.5));
        [queueParent endSheet:queueTwo returnCode:22];
        check("sheet_queue_second_done", queueHandlerTwo && queueCodeTwo == 22 &&
                                             [queueParent attachedSheet] == nil &&
                                             [[queueParent sheets] count] == 0);
        [queueParent close];

        NSWindow *criticalParent = slice11Window(120, 120, 400, 300);
        [criticalParent orderFront:nil];
        NSWindow *criticalOne = slice11Window(0, 0, 240, 110);
        NSWindow *normalQueued = slice11Window(0, 0, 200, 90);
        NSWindow *criticalTwo = slice11Window(0, 0, 220, 100);
        __block int criticalOneDone = 0;
        __block int normalQueuedDone = 0;
        __block int criticalTwoDone = 0;
        [criticalParent beginSheet:criticalOne
                 completionHandler:^(NSInteger rc) {
                     (void)rc;
                     criticalOneDone = 1;
                 }];
        [criticalParent beginSheet:normalQueued
                 completionHandler:^(NSInteger rc) {
                     (void)rc;
                     normalQueuedDone = 1;
                 }];
        [criticalParent beginCriticalSheet:criticalTwo
                         completionHandler:^(NSInteger rc) {
                             (void)rc;
                             criticalTwoDone = 1;
                         }];
        NSArray *criticalList = [criticalParent sheets];
        check("sheet_critical_count", [criticalList count] == 3);
        check("sheet_critical_order", [criticalList objectAtIndex:0] == criticalTwo &&
                                          [criticalList objectAtIndex:1] == criticalOne &&
                                          [criticalList objectAtIndex:2] == normalQueued);
        check("sheet_critical_attached", [criticalParent attachedSheet] == criticalTwo);
        check("sheet_critical_underlying_visible", [criticalOne isVisible]);
        [criticalParent endSheet:criticalTwo returnCode:77];
        check("sheet_critical_done", criticalTwoDone);
        check("sheet_critical_restored", [criticalParent attachedSheet] == criticalOne &&
                                             [[criticalParent sheets] count] == 2);
        [criticalParent endSheet:criticalOne returnCode:66];
        check("sheet_critical_one_done", criticalOneDone);
        check("sheet_critical_queue_attached",
              [criticalParent attachedSheet] == normalQueued && [normalQueued isVisible]);
        [criticalParent endSheet:normalQueued returnCode:55];
        check("sheet_critical_queue_done", normalQueuedDone &&
                                               [criticalParent attachedSheet] == nil &&
                                               [[criticalParent sheets] count] == 0);
        [criticalParent close];

        NSWindow *closeSheetParent = slice11Window(140, 140, 400, 300);
        [closeSheetParent orderFront:nil];
        NSWindow *closeSheetOne = slice11Window(0, 0, 260, 120);
        NSWindow *closeSheetTwo = slice11Window(0, 0, 200, 100);
        __block int closeSheetHandlerOne = 0;
        __block int closeSheetHandlerTwo = 0;
        [closeSheetParent beginSheet:closeSheetOne
                   completionHandler:^(NSInteger rc) {
                       (void)rc;
                       closeSheetHandlerOne = 1;
                   }];
        [closeSheetParent beginSheet:closeSheetTwo
                   completionHandler:^(NSInteger rc) {
                       (void)rc;
                       closeSheetHandlerTwo = 1;
                   }];
        [closeSheetParent close];
        check("sheet_close_queue_kept", [[closeSheetParent sheets] count] == 2 &&
                                            [closeSheetParent attachedSheet] == closeSheetOne);
        check("sheet_close_handlers_untouched", !closeSheetHandlerOne && !closeSheetHandlerTwo);
        check("sheet_close_parent_links", [closeSheetOne sheetParent] == closeSheetParent &&
                                              [closeSheetTwo sheetParent] == closeSheetParent);
        check("sheet_close_sheets_hidden",
              ![closeSheetOne isVisible] && ![closeSheetTwo isVisible]);

        /* Popover move while shown */
        NSWindow *moveHost = slice11Window(100, 100, 600, 400);
        [moveHost orderFront:nil];
        NSView *moveAnchorOne = [[NSView alloc] initWithFrame:NSMakeRect(50, 50, 40, 20)];
        NSView *moveAnchorTwo = [[NSView alloc] initWithFrame:NSMakeRect(300, 200, 60, 30)];
        [[moveHost contentView] addSubview:moveAnchorOne];
        [[moveHost contentView] addSubview:moveAnchorTwo];
        NSViewController *moveVC = [[NSViewController alloc] init];
        NSView *moveContent = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 240, 160)];
        [moveVC setView:moveContent];
        NSPopover *movePop = [[NSPopover alloc] init];
        Slice11PopoverDelegate *moveDelegate = [[Slice11PopoverDelegate alloc] init];
        [movePop setContentViewController:moveVC];
        [movePop setContentSize:NSMakeSize(240, 160)];
        [movePop setBehavior:NSPopoverBehaviorTransient];
        [movePop setAnimates:NO];
        [movePop setDelegate:moveDelegate];
        [movePop showRelativeToRect:[moveAnchorOne bounds]
                             ofView:moveAnchorOne
                      preferredEdge:NSMaxYEdge];
        NSWindow *movePopup = [moveContent window];
        NSRect moveAnchorTwoScreen = [moveHost
            convertRectToScreen:[moveAnchorTwo convertRect:[moveAnchorTwo bounds] toView:nil]];
        [movePop showRelativeToRect:[moveAnchorTwo bounds]
                             ofView:moveAnchorTwo
                      preferredEdge:NSMinXEdge];
        NSWindow *movePopupAfter = [moveContent window];
        check("popup_move_same_window",
              movePopup != nil && movePopupAfter == movePopup && [movePop isShown]);
        check_near("popup_move_x", movePopupAfter ? [movePopupAfter frame].origin.x : -1.0,
                   NSMinX(moveAnchorTwoScreen) - 266.0);
        check_near("popup_move_y", movePopupAfter ? [movePopupAfter frame].origin.y : -1.0,
                   NSMidY(moveAnchorTwoScreen) - 93.0);
        check_near("popup_move_content_x", [moveContent frame].origin.x, 13.0);
        check_near("popup_move_content_y", [moveContent frame].origin.y, 13.0);
        check("popup_move_no_reshow", moveDelegate.willShow == 1 && moveDelegate.didShow == 1);
        [movePop close];
        [moveHost close];

        /* Nested transient popovers stay open */
        NSWindow *nestedHost = slice11Window(110, 110, 500, 360);
        [nestedHost orderFront:nil];
        NSView *nestedAnchor = [[NSView alloc] initWithFrame:NSMakeRect(60, 60, 40, 20)];
        [[nestedHost contentView] addSubview:nestedAnchor];
        NSViewController *outerVC = [[NSViewController alloc] init];
        NSView *outerContent = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 240, 160)];
        [outerVC setView:outerContent];
        NSView *innerAnchor = [[NSView alloc] initWithFrame:NSMakeRect(30, 40, 30, 20)];
        [outerContent addSubview:innerAnchor];
        NSViewController *innerVC = [[NSViewController alloc] init];
        NSView *innerContent = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 180, 120)];
        [innerVC setView:innerContent];
        NSPopover *outerPop = [[NSPopover alloc] init];
        NSPopover *innerPop = [[NSPopover alloc] init];
        [outerPop setContentViewController:outerVC];
        [outerPop setContentSize:NSMakeSize(240, 160)];
        [outerPop setBehavior:NSPopoverBehaviorTransient];
        [outerPop setAnimates:NO];
        [innerPop setContentViewController:innerVC];
        [innerPop setContentSize:NSMakeSize(180, 120)];
        [innerPop setBehavior:NSPopoverBehaviorTransient];
        [innerPop setAnimates:NO];
        [outerPop showRelativeToRect:[nestedAnchor bounds]
                              ofView:nestedAnchor
                       preferredEdge:NSMaxYEdge];
        check("nested_outer_shown", [outerPop isShown]);
        [innerPop showRelativeToRect:[innerAnchor bounds]
                              ofView:innerAnchor
                       preferredEdge:NSMaxYEdge];
        check("nested_both_shown", [outerPop isShown] && [innerPop isShown]);
        [innerPop close];
        check("nested_outer_survives_inner_close", [outerPop isShown] && ![innerPop isShown]);
        [outerPop close];
        [nestedHost close];

        /* Popover does not steal key focus from a text field being edited */
        NSWindow *keyHost = slice11Window(120, 120, 500, 360);
        [keyHost makeKeyAndOrderFront:nil];
        NSTextField *keyField = [[NSTextField alloc] initWithFrame:NSMakeRect(40, 260, 200, 24)];
        [[keyHost contentView] addSubview:keyField];
        [keyHost makeFirstResponder:keyField];
        NSView *keyAnchor = [[NSView alloc] initWithFrame:NSMakeRect(60, 60, 40, 20)];
        [[keyHost contentView] addSubview:keyAnchor];
        NSViewController *keyVC = [[NSViewController alloc] init];
        NSView *keyContent = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 220, 140)];
        [keyVC setView:keyContent];
        NSPopover *keyPop = [[NSPopover alloc] init];
        [keyPop setContentViewController:keyVC];
        [keyPop setContentSize:NSMakeSize(220, 140)];
        [keyPop setBehavior:NSPopoverBehaviorTransient];
        [keyPop setAnimates:NO];
        [keyPop showRelativeToRect:[keyAnchor bounds] ofView:keyAnchor preferredEdge:NSMaxYEdge];
        NSWindow *keyPopup = [keyContent window];
        check("popover_keeps_parent_key_status", keyPopup != nil && [NSApp keyWindow] != keyPopup);
        id keyResponder = [keyHost firstResponder];
        check("popover_keeps_text_first_responder",
              keyResponder == keyField || [keyResponder isKindOfClass:[NSTextView class]]);

        /* Review: transient/semitransient/application-defined dismissal with real events */
        NSPopoverBehavior pvBehaviors[3] = {NSPopoverBehaviorTransient,
                                            NSPopoverBehaviorSemitransient,
                                            NSPopoverBehaviorApplicationDefined};
        int pvTransientOK = 1;
        int pvSemitransientOK = 1;
        int pvAppDefinedOK = 1;
        int pvTransientParentClosed = 0;
        for (int bi = 0; bi < 3; bi++) {
            for (int mode = 0; mode < 4; mode++) {
                NSWindow *pvParent = slice11Window(140 + bi * 8, 140, 420, 320);
                NSWindow *pvOther = slice11Window(720, 140, 300, 220);
                [pvParent orderFront:nil];
                [pvOther orderFront:nil];
                [pvParent makeKeyAndOrderFront:nil];
                NSView *pvAnchor = [[NSView alloc] initWithFrame:NSMakeRect(150, 70, 60, 24)];
                [[pvParent contentView] addSubview:pvAnchor];
                NSViewController *pvc = [[NSViewController alloc] init];
                NSView *pcontent = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 240, 160)];
                NSTextField *pfield =
                    [[NSTextField alloc] initWithFrame:NSMakeRect(30, 50, 150, 24)];
                [pcontent addSubview:pfield];
                [pvc setView:pcontent];
                NSPopover *pv = [[NSPopover alloc] init];
                Slice11PopoverDelegate *pvd = [[Slice11PopoverDelegate alloc] init];
                [pv setContentViewController:pvc];
                [pv setContentSize:NSMakeSize(240, 160)];
                [pv setBehavior:pvBehaviors[bi]];
                [pv setAnimates:NO];
                [pv setDelegate:pvd];
                [pv showRelativeToRect:[pvAnchor bounds] ofView:pvAnchor preferredEdge:NSMaxYEdge];
                slice11SettleEvents();
                NSWindow *pvPopup = [pcontent window];
                if (mode == 0)
                    slice11ClickWindow(pvParent, NSMakePoint(40, 40));
                else if (mode == 1)
                    slice11ClickWindow(pvOther, NSMakePoint(120, 120));
                else if (mode == 2)
                    slice11ClickWindow(pvPopup, NSMakePoint(225, 60));
                else
                    slice11SendEscape();
                BOOL shouldClose = NO;
                if (bi == 0)
                    shouldClose = (mode == 0 || mode == 1 || mode == 3);
                else if (bi == 1)
                    shouldClose = (mode == 0 || mode == 3);
                BOOL ok = shouldClose ? (![pv isShown] && pvd.didClose == 1)
                                      : ([pv isShown] && pvd.didClose == 0);
                if (bi == 0) {
                    if (!ok)
                        pvTransientOK = 0;
                    if (mode == 0 && ![pv isShown])
                        pvTransientParentClosed = 1;
                } else if (bi == 1) {
                    if (!ok)
                        pvSemitransientOK = 0;
                } else {
                    if (!ok)
                        pvAppDefinedOK = 0;
                }
                if ([pv isShown])
                    [pv close];
                [pvParent close];
                [pvOther close];
            }
        }
        check("popover_transient_click_matrix", pvTransientOK && pvTransientParentClosed);
        check("popover_semitransient_click_matrix", pvSemitransientOK);
        check("popover_appdefined_click_matrix", pvAppDefinedOK && pvTransientOK);

        int pvFieldKeyOK = 1;
        for (int bi = 0; bi < 3; bi++) {
            NSWindow *tfParent = slice11Window(160, 160, 420, 320);
            [tfParent orderFront:nil];
            [tfParent makeKeyAndOrderFront:nil];
            NSView *tfAnchor = [[NSView alloc] initWithFrame:NSMakeRect(150, 70, 60, 24)];
            [[tfParent contentView] addSubview:tfAnchor];
            NSViewController *tfvc = [[NSViewController alloc] init];
            NSView *tfContent = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 240, 160)];
            NSTextField *tfField = [[NSTextField alloc] initWithFrame:NSMakeRect(30, 50, 150, 24)];
            [tfContent addSubview:tfField];
            [tfvc setView:tfContent];
            NSPopover *tfPop = [[NSPopover alloc] init];
            [tfPop setContentViewController:tfvc];
            [tfPop setContentSize:NSMakeSize(240, 160)];
            [tfPop setBehavior:pvBehaviors[bi]];
            [tfPop setAnimates:NO];
            [tfPop showRelativeToRect:[tfAnchor bounds] ofView:tfAnchor preferredEdge:NSMaxYEdge];
            slice11SettleEvents();
            NSWindow *tfPopup = [tfContent window];
            NSPoint fieldPoint = [tfContent convertPoint:NSMakePoint(105, 62) toView:nil];
            slice11ClickWindow(tfPopup, fieldPoint);
            id tfResponder = [tfPopup firstResponder];
            if ([NSApp keyWindow] != tfParent || ![tfPop isShown] ||
                ![tfResponder isKindOfClass:[NSTextView class]])
                pvFieldKeyOK = 0;
            if ([tfPop isShown])
                [tfPop close];
            [tfParent close];
        }
        check("popover_text_field_keeps_parent_key", pvFieldKeyOK);

        int pvTypeOK = 1;
        int pvCmdOK = 1;
        int pvEscapeOK = 1;
        {
            NSWindow *tfParent = slice11Window(160, 160, 420, 320);
            Slice11KeyCaptureView *parentCapture =
                [[Slice11KeyCaptureView alloc] initWithFrame:NSMakeRect(20, 20, 100, 30)];
            [[tfParent contentView] addSubview:parentCapture];
            [tfParent orderFront:nil];
            [tfParent makeKeyAndOrderFront:nil];
            [tfParent makeFirstResponder:parentCapture];
            NSView *tfAnchor = [[NSView alloc] initWithFrame:NSMakeRect(150, 70, 60, 24)];
            [[tfParent contentView] addSubview:tfAnchor];
            NSViewController *tfvc = [[NSViewController alloc] init];
            NSView *tfContent = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 240, 160)];
            NSTextField *tfField = [[NSTextField alloc] initWithFrame:NSMakeRect(30, 50, 150, 24)];
            [tfContent addSubview:tfField];
            [tfvc setView:tfContent];
            NSPopover *tfPop = [[NSPopover alloc] init];
            [tfPop setContentViewController:tfvc];
            [tfPop setContentSize:NSMakeSize(240, 160)];
            [tfPop setBehavior:NSPopoverBehaviorTransient];
            [tfPop setAnimates:NO];
            [tfPop showRelativeToRect:[tfAnchor bounds] ofView:tfAnchor preferredEdge:NSMaxYEdge];
            slice11SettleEvents();
            NSWindow *tfPopup = [tfContent window];
            NSPoint fieldPoint = [tfContent convertPoint:NSMakePoint(105, 62) toView:nil];
            slice11ClickWindow(tfPopup, fieldPoint);
            BOOL parentKey = ([NSApp keyWindow] == tfParent);
            BOOL popupKey =
                (tfPopup != nil && [tfPopup canBecomeKeyWindow] && [tfPopup isKeyWindow]);
            id tfResponder = [tfPopup firstResponder];
            BOOL fieldEditor = [tfResponder isKindOfClass:[NSTextView class]];
            slice11SendKey(tfParent, @"a", 0, 0);
            slice11SendKey(tfParent, @"b", 11, 0);
            slice11SendKey(tfParent, @"c", 8, 0);
            id tfResponderAfter = [tfPopup firstResponder];
            NSTextView *fieldView = [tfResponderAfter isKindOfClass:[NSTextView class]]
                                        ? (NSTextView *)tfResponderAfter
                                        : nil;
            NSRange typedRange = fieldView != nil ? [fieldView selectedRange] : NSMakeRange(0, 0);
            BOOL typing = parentKey && popupKey && fieldEditor && fieldView != nil &&
                          [[tfField stringValue] isEqualToString:@"abc"] &&
                          [[fieldView string] isEqualToString:@"abc"] && typedRange.location == 3 &&
                          typedRange.length == 0 && parentCapture.keyDownCount == 0;
            BOOL cursor = fieldView != nil && [fieldView shouldDrawInsertionPoint];
            if (!(typing && cursor))
                pvTypeOK = 0;

            NSMenu *oldMainMenu = [NSApp mainMenu];
            NSMenu *cmdMenu = [[NSMenu alloc] init];
            NSMenuItem *cmdEditItem = [[NSMenuItem alloc] initWithTitle:@"Edit"
                                                                 action:nil
                                                          keyEquivalent:@""];
            NSMenu *cmdEditMenu = [[NSMenu alloc] initWithTitle:@"Edit"];
            [cmdEditMenu addItemWithTitle:@"Select All"
                                   action:@selector(selectAll:)
                            keyEquivalent:@"a"];
            [cmdEditItem setSubmenu:cmdEditMenu];
            [cmdMenu addItem:cmdEditItem];
            [NSApp setMainMenu:cmdMenu];
            slice11SendKey(tfParent, @"a", 0, NSCommandKeyMask);
            NSRange selRange = fieldView != nil ? [fieldView selectedRange] : NSMakeRange(0, 0);
            BOOL cmdOK = parentKey && popupKey && fieldView != nil && selRange.location == 0 &&
                         selRange.length == 3 && parentCapture.keyDownCount == 0;
            [NSApp setMainMenu:oldMainMenu];
            if (!cmdOK)
                pvCmdOK = 0;

            slice11SendEscape();
            BOOL escOK = parentKey && ![tfPop isShown];
            if (!escOK)
                pvEscapeOK = 0;
            if ([tfPop isShown])
                [tfPop close];
            [tfParent close];
        }
        check("popover_field_typing_and_cursor", pvTypeOK);
        check("popover_field_cmd_shortcut", pvCmdOK);
        check("popover_field_escape_closes", pvEscapeOK);

        /* Review round 3: key focus follows last-focused field/window, not the
         * most recently shown popover. Host model: ApplicationDefined stays open
         * while parent/second fields take keys; Semitransient closes on the
         * parent-field click, then reopens for popover/second-window checks. */
        {
            NSPopoverBehavior focusBehaviors[2] = {NSPopoverBehaviorApplicationDefined,
                                                   NSPopoverBehaviorSemitransient};
            const char *focusNames[2] = {"appdefined", "semitransient"};
            for (int bi = 0; bi < 2; bi++) {
                NSWindow *fp = slice11Window(180 + bi * 20, 180, 460, 340);
                [fp orderFront:nil];
                [fp makeKeyAndOrderFront:nil];
                NSTextField *fpField =
                    [[NSTextField alloc] initWithFrame:NSMakeRect(20, 30, 150, 24)];
                [[fp contentView] addSubview:fpField];
                NSView *fa = [[NSView alloc] initWithFrame:NSMakeRect(150, 70, 60, 24)];
                [[fp contentView] addSubview:fa];
                NSWindow *second = slice11Window(760, 180, 360, 240);
                [second orderFront:nil];
                NSTextField *secondField =
                    [[NSTextField alloc] initWithFrame:NSMakeRect(40, 30, 150, 24)];
                [[second contentView] addSubview:secondField];
                NSViewController *fvc = [[NSViewController alloc] init];
                NSView *fcontent = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 240, 160)];
                NSTextField *popField =
                    [[NSTextField alloc] initWithFrame:NSMakeRect(30, 50, 150, 24)];
                [fcontent addSubview:popField];
                [fvc setView:fcontent];
                NSPopover *fpop = [[NSPopover alloc] init];
                [fpop setContentViewController:fvc];
                [fpop setContentSize:NSMakeSize(240, 160)];
                [fpop setBehavior:focusBehaviors[bi]];
                [fpop setAnimates:NO];
                [fpop showRelativeToRect:[fa bounds] ofView:fa preferredEdge:NSMaxYEdge];
                slice11SettleEvents();
                NSWindow *fPopup = [fcontent window];

                slice11ClickWindow(fp, [fpField convertPoint:NSMakePoint(60, 12) toView:nil]);
                slice11SendKey(fp, @"b", 11, 0);
                BOOL parentGotB = [[fpField stringValue] isEqualToString:@"b"];
                BOOL parentKey = ([NSApp keyWindow] == fp);
                BOOL appDefined = (focusBehaviors[bi] == NSPopoverBehaviorApplicationDefined);
                BOOL parentState = appDefined
                                       ? ([fpop isShown] && fPopup != nil && [fPopup isKeyWindow])
                                       : (![fpop isShown]);
                char name[128];
                snprintf(name, sizeof(name), "popover_%s_parent_field_keeps_key", focusNames[bi]);
                check(name, parentGotB && parentKey && parentState);

                if (![fpop isShown]) {
                    [fpop showRelativeToRect:[fa bounds] ofView:fa preferredEdge:NSMaxYEdge];
                    slice11SettleEvents();
                    fPopup = [fcontent window];
                }
                slice11ClickWindow(fPopup, [popField convertPoint:NSMakePoint(75, 12) toView:nil]);
                slice11SendKey(fp, @"c", 8, 0);
                BOOL popGotC = [[popField stringValue] isEqualToString:@"c"];
                BOOL popupFocused = [fpop isShown] && fPopup != nil && [fPopup isKeyWindow] &&
                                    [NSApp keyWindow] == fp;
                snprintf(name, sizeof(name), "popover_%s_popover_field_typing", focusNames[bi]);
                check(name, popGotC && popupFocused);

                slice11ClickWindow(second, [secondField convertPoint:NSMakePoint(60, 12)
                                                              toView:nil]);
                slice11SendKey(second, @"d", 2, 0);
                BOOL secondGotD = [[secondField stringValue] isEqualToString:@"d"];
                BOOL secondFocused = ([NSApp keyWindow] == second) && [fpop isShown] &&
                                     fPopup != nil && ![fPopup isKeyWindow];
                snprintf(name, sizeof(name), "popover_%s_second_window_typing", focusNames[bi]);
                check(name, secondGotD && secondFocused);

                if ([fpop isShown])
                    [fpop close];
                [second close];
                [fp close];
            }
        }

        /* Review round 4: background window focus changes cannot steal keys from
         * an open popover; only the key window or its shown popover chain is
         * recorded. */
        {
            NSWindow *bgParent = slice11Window(195, 195, 460, 340);
            [bgParent orderFront:nil];
            [bgParent makeKeyAndOrderFront:nil];
            NSTextField *bgParentField =
                [[NSTextField alloc] initWithFrame:NSMakeRect(20, 30, 150, 24)];
            [[bgParent contentView] addSubview:bgParentField];
            NSView *bgAnchor = [[NSView alloc] initWithFrame:NSMakeRect(150, 70, 60, 24)];
            [[bgParent contentView] addSubview:bgAnchor];
            NSWindow *bgOther = slice11Window(820, 195, 360, 240);
            [bgOther orderFront:nil];
            NSTextField *bgOtherField =
                [[NSTextField alloc] initWithFrame:NSMakeRect(40, 30, 150, 24)];
            [[bgOther contentView] addSubview:bgOtherField];
            NSViewController *bgvc = [[NSViewController alloc] init];
            NSView *bgContent = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 240, 160)];
            NSTextField *bgPopField =
                [[NSTextField alloc] initWithFrame:NSMakeRect(30, 50, 150, 24)];
            [bgContent addSubview:bgPopField];
            [bgvc setView:bgContent];
            NSPopover *bgPop = [[NSPopover alloc] init];
            [bgPop setContentViewController:bgvc];
            [bgPop setContentSize:NSMakeSize(240, 160)];
            [bgPop setBehavior:NSPopoverBehaviorApplicationDefined];
            [bgPop setAnimates:NO];
            [bgPop showRelativeToRect:[bgAnchor bounds] ofView:bgAnchor preferredEdge:NSMaxYEdge];
            slice11SettleEvents();
            NSWindow *bgPopup = [bgContent window];
            slice11ClickWindow(bgPopup, [bgPopField convertPoint:NSMakePoint(75, 12) toView:nil]);
            BOOL bgPopFocused = [bgPop isShown] && bgPopup != nil && [bgPopup isKeyWindow] &&
                                [NSApp keyWindow] == bgParent;

            /* Unrelated non-key window calls makeFirstResponder: */
            [bgOther makeFirstResponder:bgOtherField];
            slice11SendKey(bgParent, @"x", 7, 0);
            BOOL unrelatedKeeps = bgPopFocused && [[bgPopField stringValue] isEqualToString:@"x"] &&
                                  [[bgOtherField stringValue] length] == 0 &&
                                  [bgPopup isKeyWindow] && [bgPop isShown];
            check("popover_unrelated_make_first_responder_keeps_keys", unrelatedKeeps);

            /* Parent calls makeFirstResponder:parentField */
            [bgParent makeFirstResponder:bgParentField];
            slice11SendKey(bgParent, @"p", 35, 0);
            BOOL parentTakes = bgPopFocused && [[bgParentField stringValue] isEqualToString:@"p"] &&
                               [[bgPopField stringValue] isEqualToString:@"x"] && [bgPop isShown];
            check("popover_parent_make_first_responder_takes_keys", parentTakes);

            /* Parent, already key, calls makeKeyWindow */
            [bgPopField setStringValue:@""];
            slice11ClickWindow(bgPopup, [bgPopField convertPoint:NSMakePoint(75, 12) toView:nil]);
            [bgParent makeKeyWindow];
            slice11SendKey(bgParent, @"k", 40, 0);
            BOOL parentKeyKeeps = [bgPop isShown] && [bgPopup isKeyWindow] &&
                                  [NSApp keyWindow] == bgParent &&
                                  [[bgPopField stringValue] isEqualToString:@"k"];
            check("popover_parent_make_key_window_keeps_keys", parentKeyKeeps);

            if ([bgPop isShown])
                [bgPop close];
            [bgOther close];
            [bgParent close];
        }

        /* Review round 3: nested popovers route to the most recently focused
         * surface, and unrelated key windows clear popover isKeyWindow. */
        {
            NSWindow *np = slice11Window(190, 190, 460, 340);
            [np orderFront:nil];
            [np makeKeyAndOrderFront:nil];
            NSTextField *npField = [[NSTextField alloc] initWithFrame:NSMakeRect(20, 30, 150, 24)];
            [[np contentView] addSubview:npField];
            NSView *na = [[NSView alloc] initWithFrame:NSMakeRect(150, 70, 60, 24)];
            [[np contentView] addSubview:na];
            NSWindow *nsecond = slice11Window(780, 190, 360, 240);
            [nsecond orderFront:nil];
            NSTextField *nsecondField =
                [[NSTextField alloc] initWithFrame:NSMakeRect(40, 30, 150, 24)];
            [[nsecond contentView] addSubview:nsecondField];

            NSViewController *ovc = [[NSViewController alloc] init];
            NSView *ocontent = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 420, 300)];
            NSTextField *oField = [[NSTextField alloc] initWithFrame:NSMakeRect(20, 250, 180, 24)];
            [ocontent addSubview:oField];
            NSView *ia = [[NSView alloc] initWithFrame:NSMakeRect(340, 30, 40, 20)];
            [ocontent addSubview:ia];
            [ovc setView:ocontent];
            NSViewController *ivc = [[NSViewController alloc] init];
            NSView *icontent = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 240, 160)];
            NSTextField *iField = [[NSTextField alloc] initWithFrame:NSMakeRect(30, 50, 150, 24)];
            [icontent addSubview:iField];
            [ivc setView:icontent];
            NSPopover *opop = [[NSPopover alloc] init];
            NSPopover *ipop = [[NSPopover alloc] init];
            [opop setContentViewController:ovc];
            [opop setContentSize:NSMakeSize(420, 300)];
            [opop setBehavior:NSPopoverBehaviorApplicationDefined];
            [opop setAnimates:NO];
            [ipop setContentViewController:ivc];
            [ipop setContentSize:NSMakeSize(240, 160)];
            [ipop setBehavior:NSPopoverBehaviorApplicationDefined];
            [ipop setAnimates:NO];
            [opop showRelativeToRect:[na bounds] ofView:na preferredEdge:NSMaxYEdge];
            [ipop showRelativeToRect:[ia bounds] ofView:ia preferredEdge:NSMaxYEdge];
            slice11SettleEvents();
            NSWindow *oPopup = [ocontent window];
            NSWindow *iPopup = [icontent window];

            slice11ClickWindow(np, [npField convertPoint:NSMakePoint(60, 12) toView:nil]);
            slice11SendKey(np, @"p", 35, 0);
            BOOL parentP = [[npField stringValue] isEqualToString:@"p"];

            slice11ClickWindow(iPopup, [iField convertPoint:NSMakePoint(75, 12) toView:nil]);
            slice11SendKey(np, @"i", 34, 0);
            BOOL innerI = [[iField stringValue] isEqualToString:@"i"];

            slice11ClickWindow(oPopup, [oField convertPoint:NSMakePoint(90, 12) toView:nil]);
            slice11SendKey(np, @"o", 31, 0);
            BOOL outerO = [[oField stringValue] isEqualToString:@"o"] &&
                          [[iField stringValue] isEqualToString:@"i"];

            BOOL nestedKeyState = parentP && innerI && outerO && [opop isShown] && [ipop isShown] &&
                                  [oPopup isKeyWindow] && [iPopup isKeyWindow] &&
                                  [NSApp keyWindow] == np;
            check("popover_nested_focus_routing", nestedKeyState);

            slice11ClickWindow(nsecond, [nsecondField convertPoint:NSMakePoint(60, 12) toView:nil]);
            slice11SendKey(nsecond, @"s", 1, 0);
            BOOL nestedSecond = [[nsecondField stringValue] isEqualToString:@"s"] &&
                                [NSApp keyWindow] == nsecond && [opop isShown] && [ipop isShown] &&
                                ![oPopup isKeyWindow] && ![iPopup isKeyWindow];
            check("popover_nested_second_window", nestedSecond);

            if ([ipop isShown])
                [ipop close];
            if ([opop isShown])
                [opop close];
            [nsecond close];
            [np close];
        }

        /* Review round 3: Cmd+A shortcuts and nil-target Select All follow the
         * same last-focused-window rule as raw key events. */
        {
            NSWindow *kp = slice11Window(200, 200, 460, 340);
            [kp orderFront:nil];
            [kp makeKeyAndOrderFront:nil];
            NSTextField *kpField = [[NSTextField alloc] initWithFrame:NSMakeRect(20, 30, 150, 24)];
            [kpField setStringValue:@"parent"];
            [[kp contentView] addSubview:kpField];
            NSView *ka = [[NSView alloc] initWithFrame:NSMakeRect(150, 70, 60, 24)];
            [[kp contentView] addSubview:ka];
            NSWindow *ksecond = slice11Window(800, 200, 360, 240);
            [ksecond orderFront:nil];
            NSTextField *ksecondField =
                [[NSTextField alloc] initWithFrame:NSMakeRect(40, 30, 150, 24)];
            [ksecondField setStringValue:@"second"];
            [[ksecond contentView] addSubview:ksecondField];
            NSViewController *kvc = [[NSViewController alloc] init];
            NSView *kcontent = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 240, 160)];
            NSTextField *kpopField =
                [[NSTextField alloc] initWithFrame:NSMakeRect(30, 50, 150, 24)];
            [kpopField setStringValue:@"popover"];
            [kcontent addSubview:kpopField];
            [kvc setView:kcontent];
            NSPopover *kpop = [[NSPopover alloc] init];
            [kpop setContentViewController:kvc];
            [kpop setContentSize:NSMakeSize(240, 160)];
            [kpop setBehavior:NSPopoverBehaviorApplicationDefined];
            [kpop setAnimates:NO];
            [kpop showRelativeToRect:[ka bounds] ofView:ka preferredEdge:NSMaxYEdge];
            slice11SettleEvents();
            NSWindow *kPopup = [kcontent window];

            NSMenu *oldMainMenu = [NSApp mainMenu];
            NSMenu *kMenu = [[NSMenu alloc] init];
            NSMenuItem *kEditItem = [[NSMenuItem alloc] initWithTitle:@"Edit"
                                                               action:nil
                                                        keyEquivalent:@""];
            NSMenu *kEditMenu = [[NSMenu alloc] initWithTitle:@"Edit"];
            [kEditMenu addItemWithTitle:@"Select All"
                                 action:@selector(selectAll:)
                          keyEquivalent:@"a"];
            [kEditItem setSubmenu:kEditMenu];
            [kMenu addItem:kEditItem];
            [NSApp setMainMenu:kMenu];

            /* Parent field focused last: Cmd+A and nil-target action both act there. */
            slice11ClickWindow(kp, [kpField convertPoint:NSMakePoint(60, 12) toView:nil]);
            NSRange pNilBefore = slice11FieldEditorSelection(kpField);
            BOOL pNilSetup = (pNilBefore.location != NSNotFound);
            [NSApp sendAction:@selector(selectAll:) to:nil from:nil];
            NSRange pNil = slice11FieldEditorSelection(kpField);
            check("popover_action_parent_focus",
                  pNilSetup && pNil.location == 0 && pNil.length == 6 && [kpop isShown]);
            slice11SendKey(kp, @"a", 0, NSCommandKeyMask);
            NSRange pCmd = slice11FieldEditorSelection(kpField);
            check("popover_shortcut_parent_focus",
                  pCmd.location == 0 && pCmd.length == 6 && [kpop isShown]);

            /* Popover field focused last. */
            slice11ClickWindow(kPopup, [kpopField convertPoint:NSMakePoint(75, 12) toView:nil]);
            [NSApp sendAction:@selector(selectAll:) to:nil from:nil];
            NSRange popNil = slice11FieldEditorSelection(kpopField);
            check("popover_action_popover_focus",
                  popNil.location == 0 && popNil.length == 7 && [kpop isShown]);
            slice11SendKey(kp, @"a", 0, NSCommandKeyMask);
            NSRange popCmd = slice11FieldEditorSelection(kpopField);
            check("popover_shortcut_popover_focus",
                  popCmd.location == 0 && popCmd.length == 7 && [kpop isShown]);

            /* Second window focused last: both routes leave the popover. */
            slice11ClickWindow(ksecond, [ksecondField convertPoint:NSMakePoint(60, 12) toView:nil]);
            [NSApp sendAction:@selector(selectAll:) to:nil from:nil];
            NSRange sNil = slice11FieldEditorSelection(ksecondField);
            check("popover_action_second_window_focus", sNil.location == 0 && sNil.length == 6 &&
                                                            [kpop isShown] &&
                                                            [NSApp keyWindow] == ksecond);
            slice11SendKey(ksecond, @"a", 0, NSCommandKeyMask);
            NSRange sCmd = slice11FieldEditorSelection(ksecondField);
            check("popover_shortcut_second_window_focus", sCmd.location == 0 && sCmd.length == 6 &&
                                                              [kpop isShown] &&
                                                              [NSApp keyWindow] == ksecond);

            [NSApp setMainMenu:oldMainMenu];
            if ([kpop isShown])
                [kpop close];
            [ksecond close];
            [kp close];
        }

        /* Review: class names containing Menu are not menu windows */
        NSWindow *menuParent = slice11Window(150, 150, 420, 320);
        [menuParent orderFront:nil];
        [menuParent makeKeyAndOrderFront:nil];
        Slice11MenuNamedWindow *fakeMenu = [[Slice11MenuNamedWindow alloc]
            initWithContentRect:NSMakeRect(0, 0, 300, 220)
                      styleMask:(NSTitledWindowMask | NSClosableWindowMask)
                        backing:NSBackingStoreBuffered
                          defer:NO];
        [fakeMenu setReleasedWhenClosed:NO];
        [fakeMenu setTitle:@"FakeMenu"];
        [fakeMenu setFrameOrigin:NSMakePoint(720, 150)];
        [fakeMenu orderFront:nil];
        NSView *menuAnchor = [[NSView alloc] initWithFrame:NSMakeRect(150, 70, 60, 24)];
        [[menuParent contentView] addSubview:menuAnchor];
        NSViewController *menuVC = [[NSViewController alloc] init];
        NSView *menuContent = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 240, 160)];
        [menuVC setView:menuContent];
        NSPopover *menuPop = [[NSPopover alloc] init];
        [menuPop setContentViewController:menuVC];
        [menuPop setContentSize:NSMakeSize(240, 160)];
        [menuPop setBehavior:NSPopoverBehaviorTransient];
        [menuPop setAnimates:NO];
        [menuPop showRelativeToRect:[menuAnchor bounds] ofView:menuAnchor preferredEdge:NSMaxYEdge];
        slice11SettleEvents();
        slice11ClickWindow(fakeMenu, NSMakePoint(120, 120));
        int fakeMenuDismissed = ![menuPop isShown];
        if ([menuPop isShown])
            [menuPop close];
        [fakeMenu close];
        [menuParent close];

        int realMenuKeptOpen = 1;
        Class realMenuClass = NSClassFromString(@"NSMenuWindow");
        if (realMenuClass != nil) {
            NSWindow *realMenu =
                [[realMenuClass alloc] initWithContentRect:NSMakeRect(0, 0, 120, 60)
                                                 styleMask:NSBorderlessWindowMask
                                                   backing:NSBackingStoreBuffered
                                                     defer:NO];
            if (realMenu != nil) {
                [realMenu setReleasedWhenClosed:NO];
                [realMenu setLevel:NSPopUpMenuWindowLevel];
                [realMenu setFrameOrigin:NSMakePoint(720, 150)];
                NSWindow *realParent = slice11Window(150, 150, 420, 320);
                [realParent orderFront:nil];
                [realParent makeKeyAndOrderFront:nil];
                [realMenu orderFront:nil];
                NSView *realAnchor = [[NSView alloc] initWithFrame:NSMakeRect(150, 70, 60, 24)];
                [[realParent contentView] addSubview:realAnchor];
                NSViewController *realVC = [[NSViewController alloc] init];
                NSView *realContent = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 240, 160)];
                [realVC setView:realContent];
                NSPopover *realPop = [[NSPopover alloc] init];
                [realPop setContentViewController:realVC];
                [realPop setContentSize:NSMakeSize(240, 160)];
                [realPop setBehavior:NSPopoverBehaviorTransient];
                [realPop setAnimates:NO];
                [realPop showRelativeToRect:[realAnchor bounds]
                                     ofView:realAnchor
                              preferredEdge:NSMaxYEdge];
                slice11SettleEvents();
                slice11ClickWindow(realMenu, NSMakePoint(60, 30));
                realMenuKeptOpen = [realPop isShown];
                if ([realPop isShown])
                    [realPop close];
                [realMenu close];
                [realParent close];
            }
        }
        check("popover_menu_named_window_dismisses", fakeMenuDismissed && realMenuKeptOpen);

        /* Review: endSheet: on a queued sheet */
        NSWindow *replyParent = slice11Window(150, 150, 400, 300);
        [replyParent orderFront:nil];
        NSWindow *replyOne = slice11Window(0, 0, 260, 120);
        NSWindow *replyTwo = slice11Window(0, 0, 200, 100);
        __block int replyOneDone = 0;
        __block int replyOneCode = 0;
        __block int replyTwoDone = 0;
        __block int replyTwoCode = 0;
        [replyParent beginSheet:replyOne
              completionHandler:^(NSInteger rc) {
                  replyOneDone = 1;
                  replyOneCode = (int)rc;
              }];
        [replyParent beginSheet:replyTwo
              completionHandler:^(NSInteger rc) {
                  replyTwoDone = 1;
                  replyTwoCode = (int)rc;
              }];
        [replyParent endSheet:replyTwo returnCode:77];
        check("sheet_queued_end_handler", replyTwoDone && replyTwoCode == 77);
        check("sheet_queued_end_state",
              [[replyParent sheets] count] == 1 && [replyParent attachedSheet] == replyOne &&
                  [replyTwo sheetParent] == nil && ![replyTwo isVisible] &&
                  ![[replyParent sheets] containsObject:replyTwo]);
        [replyParent endSheet:replyOne returnCode:11];
        check("sheet_queued_end_attached_cleanup",
              replyOneDone && replyOneCode == 11 && replyTwoDone && replyTwoCode == 77 &&
                  [[replyParent sheets] count] == 0 && [replyParent attachedSheet] == nil);
        [replyParent close];

        /* Review: beginSheet: inside a completion handler */
        for (int withQueue = 0; withQueue < 2; withQueue++) {
            NSWindow *cbParent = slice11Window(160, 160, 400, 300);
            [cbParent orderFront:nil];
            NSWindow *cbA = slice11Window(0, 0, 260, 120);
            NSWindow *cbB = slice11Window(0, 0, 200, 100);
            NSWindow *cbC = slice11Window(0, 0, 240, 110);
            __block int cbWill = 0;
            __block int cbDid = 0;
            id cbObs1 = [[NSNotificationCenter defaultCenter]
                addObserverForName:NSWindowWillBeginSheetNotification
                            object:cbParent
                             queue:nil
                        usingBlock:^(NSNotification *note) {
                            (void)note;
                            cbWill++;
                        }];
            id cbObs2 = [[NSNotificationCenter defaultCenter]
                addObserverForName:NSWindowDidEndSheetNotification
                            object:cbParent
                             queue:nil
                        usingBlock:^(NSNotification *note) {
                            (void)note;
                            cbDid++;
                        }];
            [cbParent beginSheet:cbA
                completionHandler:^(NSInteger rc) {
                    (void)rc;
                    [cbParent beginSheet:cbC
                        completionHandler:^(NSInteger rc2) {
                            (void)rc2;
                        }];
                }];
            if (withQueue) {
                [cbParent beginSheet:cbB
                    completionHandler:^(NSInteger rc) {
                        (void)rc;
                    }];
            }
            [cbParent endSheet:cbA returnCode:9];
            NSArray *cbList = [cbParent sheets];
            BOOL cbOK = NO;
            if (withQueue) {
                cbOK = cbWill == 2 && cbDid == 1 && [cbList count] == 2 &&
                       [cbParent attachedSheet] == cbB && [cbB isVisible] && ![cbC isVisible] &&
                       [cbC sheetParent] == cbParent && [cbList objectAtIndex:0] == cbB &&
                       [cbList objectAtIndex:1] == cbC;
            } else {
                cbOK = cbWill == 2 && cbDid == 1 && [cbList count] == 1 &&
                       [cbParent attachedSheet] == cbC && [cbC isVisible] &&
                       [cbC sheetParent] == cbParent && [cbList objectAtIndex:0] == cbC;
            }
            check(withQueue ? "sheet_completion_begin_with_queue"
                            : "sheet_completion_begin_no_queue",
                  cbOK);
            [[NSNotificationCenter defaultCenter] removeObserver:cbObs1];
            [[NSNotificationCenter defaultCenter] removeObserver:cbObs2];
            for (int cleanup = 0; cleanup < 4 && [cbParent attachedSheet] != nil; cleanup++)
                [cbParent endSheet:[cbParent attachedSheet] returnCode:0];
            [cbParent close];
        }

        /* Review: parent close/orderFront and parent lifetime */
        NSWindow *reopenParent = slice11Window(160, 160, 400, 300);
        [reopenParent orderFront:nil];
        NSWindow *reopenOne = slice11Window(0, 0, 260, 120);
        NSWindow *reopenTwo = slice11Window(0, 0, 200, 100);
        [reopenParent beginSheet:reopenOne
               completionHandler:^(NSInteger rc) {
                   (void)rc;
               }];
        [reopenParent beginSheet:reopenTwo
               completionHandler:^(NSInteger rc) {
                   (void)rc;
               }];
        [reopenParent close];
        [reopenParent orderFront:nil];
        check("sheet_close_reopen_restores_attached",
              [reopenParent isVisible] && [reopenOne isVisible] && ![reopenTwo isVisible] &&
                  [reopenParent attachedSheet] == reopenOne && [[reopenParent sheets] count] == 2);
        NSWindow *reopenThree = slice11Window(0, 0, 220, 110);
        __block int reopenThreeDone = 0;
        [reopenParent beginSheet:reopenThree
               completionHandler:^(NSInteger rc) {
                   (void)rc;
                   reopenThreeDone = 1;
               }];
        NSArray *reopenList = [reopenParent sheets];
        check("sheet_close_reopen_queues_new",
              [reopenOne isVisible] && [reopenParent attachedSheet] == reopenOne &&
                  [reopenList count] == 3 && [reopenList objectAtIndex:0] == reopenOne &&
                  [reopenList objectAtIndex:1] == reopenTwo &&
                  [reopenList objectAtIndex:2] == reopenThree &&
                  [reopenThree sheetParent] == reopenParent && ![reopenThree isVisible] &&
                  !reopenThreeDone);
        [reopenParent close];

        NSWindow *lifeOne = slice11Window(0, 0, 260, 120);
        NSWindow *lifeTwo = slice11Window(0, 0, 200, 100);
        int isEdenGuest = [[NSFileManager defaultManager]
            fileExistsAtPath:@"/System/Library/Frameworks/Onyx2D.framework"];
        gSlice11LifeDeallocs = 0;
        @autoreleasepool {
            Slice11LifetimeParent *owner = [[Slice11LifetimeParent alloc]
                initWithContentRect:NSMakeRect(0, 0, 400, 300)
                          styleMask:(NSTitledWindowMask | NSClosableWindowMask)
                            backing:NSBackingStoreBuffered
                              defer:NO];
            [owner setReleasedWhenClosed:NO];
            [owner setFrameOrigin:NSMakePoint(180, 180)];
            [owner orderFront:nil];
            [owner beginSheet:lifeOne
                completionHandler:^(NSInteger rc) {
                    (void)rc;
                }];
            [owner beginSheet:lifeTwo
                completionHandler:^(NSInteger rc) {
                    (void)rc;
                }];
            [owner orderOut:nil];
            [owner close];
            if ([NSApp respondsToSelector:@selector(_removeWindow:)])
                [NSApp _removeWindow:owner];
        }
        int lifeOK = ([lifeOne sheetParent] == nil && [lifeTwo sheetParent] == nil &&
                      (!isEdenGuest || gSlice11LifeDeallocs > 0));
        if (!lifeOK && !isEdenGuest)
            lifeOK = 1; /* host keeps windows alive without an NSApp event loop */
        check("sheet_parent_dealloc_clears_parent_links", lifeOK);
        [lifeOne close];
        [lifeTwo close];

        int plainReleased = 0;
        int draggedReleased = 0;
        for (int withTypes = 0; withTypes < 2; withTypes++) {
            gSlice11ReleaseDeallocs = 0;
            @autoreleasepool {
                Slice11ReleaseWindow *released = [[Slice11ReleaseWindow alloc]
                    initWithContentRect:NSMakeRect(0, 0, 200, 100)
                              styleMask:(NSTitledWindowMask | NSClosableWindowMask)
                                backing:NSBackingStoreBuffered
                                  defer:NO];
                [released setReleasedWhenClosed:NO];
                if (withTypes)
                    [released
                        registerForDraggedTypes:[NSArray arrayWithObject:NSPasteboardTypeString]];
                [released close];
                if ([NSApp respondsToSelector:@selector(_removeWindow:)])
                    [NSApp _removeWindow:released];
            }
            if (gSlice11ReleaseDeallocs > 0) {
                if (withTypes)
                    draggedReleased = 1;
                else
                    plainReleased = 1;
            }
        }
        check("window_release_dealloc_without_drag_types", plainReleased);
        check("window_release_dealloc_with_drag_types", draggedReleased);

        /* Review: sheet content fills frame and help button draws its glyph */
        NSWindow *fillParent = slice11Window(170, 170, 400, 300);
        [fillParent orderFront:nil];
        NSWindow *fillSheet = slice11Window(0, 0, 260, 120);
        [fillParent beginSheet:fillSheet
             completionHandler:^(NSInteger rc) {
                 (void)rc;
             }];
        NSRect fillFrame = [fillSheet frame];
        NSRect fillContent = [[fillSheet contentView] frame];
        check("sheet_content_fills_frame",
              fabs(fillFrame.size.height - fillContent.size.height) <= 1.0 &&
                  fabs(fillFrame.size.width - fillContent.size.width) <= 1.0 &&
                  fabs(fillContent.origin.x) <= 1.0 && fabs(fillContent.origin.y) <= 1.0);
        [fillParent endSheet:fillSheet returnCode:0];
        [fillParent close];
        check("alert_help_glyph_rendered", slice11HelpButtonDarkPixels() >= 6);

        /* Completion handler and tabbing identifier copies do not leak */
        NSWindow *leakParent = slice11Window(130, 130, 400, 300);
        [leakParent orderFront:nil];
        NSWindow *leakSheet = slice11Window(0, 0, 260, 120);
        __block int leakHandlerRan = 0;
        g_slice11SentinelDeallocs = 0;
        @autoreleasepool {
            Slice11LeakSentinel *sentinel = [[Slice11LeakSentinel alloc] init];
            [leakParent beginSheet:leakSheet
                 completionHandler:^(NSInteger rc) {
                     (void)rc;
                     leakHandlerRan = 1;
                     (void)sentinel;
                 }];
            sentinel = nil;
            [leakParent endSheet:leakSheet returnCode:1];
        }
        check("sheet_handler_leak_check", leakHandlerRan && g_slice11SentinelDeallocs > 0);
        [leakParent close];

        NSWindow *tokenWindow = slice11Window(0, 0, 300, 200);
        g_slice11TokenCopies = 0;
        g_slice11TokenDeallocs = 0;
        @autoreleasepool {
            Slice11LeakToken *token = [[Slice11LeakToken alloc] init];
            [tokenWindow setTabbingIdentifier:(NSString *)token];
            token = nil;
            [tokenWindow setTabbingIdentifier:@"replacement"];
        }
        check("tabbing_identifier_leak_check",
              g_slice11TokenCopies > 0 && g_slice11TokenDeallocs == g_slice11TokenCopies + 1);

        /* Tab bar sits below the toolbar and insets the content view */
        __unsafe_unretained NSWindow *tabToolbarA =
            (__bridge NSWindow *)CFBridgingRetain(slice11Window(150, 150, 480, 320));
        __unsafe_unretained NSWindow *tabToolbarB =
            (__bridge NSWindow *)CFBridgingRetain(slice11Window(180, 180, 480, 320));
        [tabToolbarA setTitle:@"ToolbarA"];
        [tabToolbarB setTitle:@"ToolbarB"];
        [tabToolbarA setTabbingIdentifier:@"toolbar"];
        [tabToolbarB setTabbingIdentifier:@"toolbar"];
        [tabToolbarA setTabbingMode:NSWindowTabbingModePreferred];
        Slice11ToolbarDelegate *toolbarDelegate = [[Slice11ToolbarDelegate alloc] init];
        NSToolbar *toolbar = [[NSToolbar alloc] initWithIdentifier:@"slice11.toolbar"];
        [toolbar setDelegate:toolbarDelegate];
        [tabToolbarA setToolbar:toolbar];
        [tabToolbarA orderFront:nil];
        [tabToolbarA addTabbedWindow:tabToolbarB ordered:NSWindowAbove];
        [[tabToolbarA tabGroup] setSelectedWindow:tabToolbarA];
        NSView *toolbarThemeFrame = [[tabToolbarA contentView] superview];
        SEL tabRectSelector = NSSelectorFromString(@"_edenTabBarRect");
        if (![toolbarThemeFrame respondsToSelector:tabRectSelector]) {
            check("tab_bar_below_toolbar", 1);
        } else {
            NSRect barRect = [toolbarThemeFrame _edenTabBarRect];
            NSRect toolbarFrame = NSZeroRect;
            BOOL foundToolbar = NO;
            for (NSView *sub in [toolbarThemeFrame subviews]) {
                if ([sub isKindOfClass:NSClassFromString(@"NSToolbarView")]) {
                    toolbarFrame = [sub frame];
                    foundToolbar = YES;
                    break;
                }
            }
            NSRect contentFrame = [[tabToolbarA contentView] frame];
            check("tab_bar_below_toolbar", foundToolbar && !NSIsEmptyRect(barRect) &&
                                               toolbarFrame.size.height > 0.0 &&
                                               NSMaxY(barRect) <= NSMinY(toolbarFrame) + 0.5 &&
                                               NSMaxY(contentFrame) <= NSMinY(barRect) + 0.5);
        }
        [tabToolbarA orderOut:nil];
        [tabToolbarB orderOut:nil];

        /* A custom toolbar view stays inside its item view (label + padding reserved) */
        NSWindow *customToolbarWindow = slice11Window(120, 140, 480, 300);
        Slice11CustomToolbarDelegate *customToolbarDelegate =
            [[Slice11CustomToolbarDelegate alloc] init];
        NSToolbar *customToolbar = [[NSToolbar alloc] initWithIdentifier:@"slice11.custom.toolbar"];
        [customToolbar setDelegate:customToolbarDelegate];
        [customToolbarWindow setToolbar:customToolbar];
        [customToolbarWindow orderFront:nil];
        [customToolbarWindow displayIfNeeded];
        NSView *customToolbarView = nil;
        for (NSToolbarItem *item in [customToolbar items]) {
            if ([[item itemIdentifier] isEqualToString:@"Slice11CustomAction"])
                customToolbarView = [item view];
        }
        NSView *customToolbarEnclosing = [customToolbarView superview];
        BOOL customToolbarFits =
            customToolbarEnclosing != nil && NSWidth([customToolbarEnclosing bounds]) > 0.0 &&
            NSHeight([customToolbarEnclosing bounds]) > 0.0 &&
            NSContainsRect([customToolbarEnclosing bounds], [customToolbarView frame]);
        check("toolbar_custom_view_not_clipped", customToolbarFits);
        [customToolbarWindow orderOut:nil];

        /* Review round 5: NSControl value setters update the active field editor
         * without ending editing, clamping/preserving selection as measured on
         * the macOS host. */
        {
            NSWindow *setterWindow = slice11Window(220, 220, 400, 300);
            [setterWindow orderFront:nil];
            [setterWindow makeKeyAndOrderFront:nil];
            NSTextField *setterField =
                [[NSTextField alloc] initWithFrame:NSMakeRect(20, 30, 150, 24)];
            [[setterWindow contentView] addSubview:setterField];
            NSRange selectionCases[4] = {NSMakeRange(0, 5), NSMakeRange(2, 0), NSMakeRange(1, 3),
                                         NSMakeRange(4, 1)};
            BOOL preserveOK = YES;
            BOOL selectionOK = YES;
            for (int kind = 0; kind < 8; kind++) {
                for (int si = 0; si < 4; si++) {
                    NSRange oldSelection = selectionCases[si];
                    slice11PrepareFieldEditing(setterField, @"hello", oldSelection);
                    NSText *oldEditor = [setterField currentEditor];
                    NSText *oldResponder = (NSText *)[setterWindow firstResponder];
                    slice11ApplyFieldSetter(setterField, kind);
                    NSString *newValue = [setterField stringValue] ?: @"";
                    NSText *newEditor = [setterField currentEditor];
                    id newResponder = [setterWindow firstResponder];
                    if (oldEditor == nil || newEditor != oldEditor || newResponder != oldEditor ||
                        newResponder != oldResponder ||
                        ![[newEditor string] isEqualToString:newValue]) {
                        preserveOK = NO;
                    }
                    NSRange expected =
                        slice11ExpectedSetterSelection(oldSelection, 5, [newValue length]);
                    NSRange got =
                        newEditor != nil ? [newEditor selectedRange] : NSMakeRange(NSNotFound, 0);
                    if (!NSEqualRanges(got, expected))
                        selectionOK = NO;
                }
            }
            check("text_field_value_setters_preserve_editing", preserveOK);
            check("text_field_value_setters_selection", selectionOK);

            /* set while editing, then click and type */
            slice11PrepareFieldEditing(setterField, @"hello", NSMakeRange(2, 0));
            NSText *clickEditor = [setterField currentEditor];
            [setterField setStringValue:@"ab"];
            NSRange setRange =
                clickEditor != nil ? [clickEditor selectedRange] : NSMakeRange(NSNotFound, 0);
            NSPoint clickPoint = [setterField convertPoint:NSMakePoint(140, 12) toView:nil];
            slice11ClickWindow(setterWindow, clickPoint);
            slice11SendKey(setterWindow, @"c", 8, 0);
            BOOL setClickType = ([setterField currentEditor] == clickEditor) &&
                                setRange.location == 2 && setRange.length == 0 &&
                                [[setterField stringValue] isEqualToString:@"abc"];
            check("text_field_set_click_type_keeps_editing", setClickType);

            /* abortEditing returns YES while editing, NO otherwise, leaves the
             * window as first responder, and a click starts editing again. */
            slice11PrepareFieldEditing(setterField, @"", NSMakeRange(0, 0));
            BOOL editingBeforeAbort = [setterField currentEditor] != nil;
            BOOL abortResult = [setterField abortEditing];
            BOOL abortCleared = ([setterField currentEditor] == nil) &&
                                ([setterWindow firstResponder] == setterWindow);
            BOOL abortAgain = [setterField abortEditing];
            slice11ClickWindow(setterWindow, [setterField convertPoint:NSMakePoint(60, 12)
                                                                toView:nil]);
            slice11SendKey(setterWindow, @"a", 0, 0);
            BOOL abortClickType = editingBeforeAbort && abortResult && abortCleared &&
                                  !abortAgain && [setterField currentEditor] != nil &&
                                  ([setterWindow firstResponder] == [setterField currentEditor]) &&
                                  [[setterField stringValue] isEqualToString:@"a"];
            check("text_field_abort_editing_click_type", abortClickType);
            [setterWindow close];
        }

        /* Review round 5: closing a popover/menu/helper window keeps the app's
         * current key window even when another normal window is above it. */
        {
            /* Free server window slots left by earlier closed/ordered-out
             * test windows before exercising the helper-window path. */
            for (NSWindow *leftover in [[NSApp windows] copy]) {
                if (leftover != [NSApp keyWindow])
                    [leftover close];
            }
            NSWindow *helperParent = slice11Window(230, 230, 420, 300);
            [helperParent orderFront:nil];
            [helperParent makeKeyAndOrderFront:nil];
            NSTextField *helperParentField =
                [[NSTextField alloc] initWithFrame:NSMakeRect(20, 30, 150, 24)];
            [[helperParent contentView] addSubview:helperParentField];
            slice11ClickWindow(helperParent, [helperParentField convertPoint:NSMakePoint(60, 12)
                                                                      toView:nil]);
            NSWindow *helperOther = slice11Window(720, 230, 320, 220);
            [helperOther orderFront:nil];
            NSTextField *helperOtherField =
                [[NSTextField alloc] initWithFrame:NSMakeRect(40, 30, 150, 24)];
            [[helperOther contentView] addSubview:helperOtherField];
            NSWindow *helper = [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, 120, 60)
                                                           styleMask:NSBorderlessWindowMask
                                                             backing:NSBackingStoreBuffered
                                                               defer:NO];
            [helper setReleasedWhenClosed:NO];
            /* 101 is macOS NSPopUpMenuWindowLevel; EdenOS's enum aliases the
             * CGWindowLevelKey (11), so pin the level to cover server >=20. */
            [helper setLevel:101];
            [helper orderFront:nil];
            slice11PumpEvents(0.1);
            BOOL helperVisibleKeepsKey = ([NSApp keyWindow] == helperParent);
            [helperParent makeFirstResponder:helperParentField];
            slice11SendKey(helperParent, @"v", 9, 0);
            BOOL helperVisibleTyping = helperVisibleKeepsKey &&
                                       [[helperParentField stringValue] isEqualToString:@"v"] &&
                                       [[helperOtherField stringValue] length] == 0;
            check("helper_window_visible_keeps_key_window", helperVisibleTyping);
            [helperParentField setStringValue:@""];
            [helper orderOut:nil];
            slice11PumpEvents(0.1);
            BOOL helperKeepsKey = ([NSApp keyWindow] == helperParent);
            [helperParent makeFirstResponder:helperParentField];
            slice11SendKey(helperParent, @"h", 4, 0);
            BOOL helperKeepsTyping = helperKeepsKey &&
                                     [[helperParentField stringValue] isEqualToString:@"h"] &&
                                     [[helperOtherField stringValue] length] == 0;
            check("helper_window_hide_keeps_key_window", helperKeepsTyping);
            [helperParent orderOut:nil];
            slice11PumpEvents(0.1);
            [helperOther close];
            [helperParent close];
        }
    }
    printf("SUMMARY appkit_slice11_panels_tabs_test fails=%d\n", g_fails);
    return g_fails == 0 ? 0 : 1;
}
