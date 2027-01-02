/*
 * EdenOS — derived from ravynOS (2021-2026, ravynOS Project).
 * EdenOS modifications: Copyright (C) 2026 Siddharth Upadhyay.
 * Licensed under this file's existing license terms.
 */

/*
 * EdenDesktopApp — the AppKit desktop shell for the arm64 desktop gate.
 *
 * Apple-faithful path: an ordinary AppKit client of WindowServer
 * (com.edenos.WindowServer), not a /dev/fb drawer. It provides:
 *
 *   - a window whose content view draws a desktop-coloured background;
 *   - an NSButton that toggles the background colour and changes its own
 *     title on every click (visible, persistent feedback);
 *   - a main menu (NSMenu) with a "Shell" menu holding a "Terminal" item;
 *     the item launches the staged GNUstep Prompt Terminal.app.
 *
 * Markers on stdout (serial console), one per state change:
 *   DESKTOP-APP-READY
 *   DESKTOP-BUTTON-CLICK <n>
 *   DESKTOP-TERMINAL-START <pid>
 *   DESKTOP-TERMINAL-FAIL <reason>
 *
 * --selftest: invoke the button action once, then the Terminal menu item,
 * then terminate after a few seconds. Used for the host-SDK validation run;
 * the guest gate always uses real QMP mouse input.
 */
#import <Foundation/Foundation.h>
#import <AppKit/AppKit.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

static NSString * const kTerminalDefaultPath =
    @"/Applications/Terminal.app/Contents/MacOS/Terminal";

@interface DesktopContentView : NSView
{
    int _state;
}
- (void)setState:(int)state;
@end

/* Gate diagnostics: prove whether the WindowServer mouse event reached the
 * button view before any NSControl tracking logic. */
@interface DesktopButton : NSButton
@end

@implementation DesktopButton
- (void)mouseDown:(NSEvent *)event
{
    printf("DESKTOP-BUTTON-DOWN x=%.0f y=%.0f\n",
           [event locationInWindow].x, [event locationInWindow].y);
    fflush(stdout);
    [super mouseDown:event];
    printf("DESKTOP-BUTTON-TRACKED\n");
    fflush(stdout);
}
@end

@implementation DesktopContentView
- (void)setState:(int)state
{
    _state = state;
    [self setNeedsDisplay:YES];
}
- (void)mouseDown:(NSEvent *)event
{
    printf("DESKTOP-CONTENT-DOWN x=%.0f y=%.0f win=%d\n",
           [event locationInWindow].x, [event locationInWindow].y,
           (int)[[self window] windowNumber]);
    fflush(stdout);
    [super mouseDown:event];
}
- (void)drawRect:(NSRect)rect
{
    /* Idle: desktop blue (same family as Apple's default). Clicked:
     * warm orange, so a screendump distinguishes the two states. */
    if (_state == 0)
        [[NSColor colorWithCalibratedRed:0.10 green:0.16 blue:0.26 alpha:1.0] setFill];
    else
        [[NSColor colorWithCalibratedRed:0.80 green:0.45 blue:0.10 alpha:1.0] setFill];
    NSRectFill(rect);

    /* A simple fixed "mark" instead of relying on text rendering. */
    [[NSColor colorWithCalibratedRed:0.95 green:0.95 blue:0.95 alpha:1.0] setFill];
    NSRectFill(NSMakeRect(24, [self bounds].size.height - 72, 160, 12));
    [[NSColor colorWithCalibratedRed:0.95 green:0.95 blue:0.95 alpha:1.0] setFill];
    NSRectFill(NSMakeRect(24, [self bounds].size.height - 52, 100, 8));
}
@end

@interface DesktopAppDelegate : NSObject
{
    NSWindow *_window;
    NSButton *_button;
    DesktopContentView *_content;
    int _clicks;
}
- (void)buttonClicked:(id)sender;
- (void)openTerminal:(id)sender;
@end

@implementation DesktopAppDelegate

- (void)buildMenu
{
    NSMenu *main = [[NSMenu alloc] initWithTitle:@"MainMenu"];

    NSMenuItem *shellItem = [[NSMenuItem alloc] initWithTitle:@"Shell"
        action:NULL keyEquivalent:@""];
    NSMenu *shell = [[NSMenu alloc] initWithTitle:@"Shell"];
    NSMenuItem *term = [[NSMenuItem alloc] initWithTitle:@"Terminal"
        action:@selector(openTerminal:) keyEquivalent:@"t"];
    [term setTarget:self];
    [shell addItem:term];
    [shellItem setSubmenu:shell];
    [main addItem:shellItem];

    NSMenuItem *quit = [[NSMenuItem alloc] initWithTitle:@"Quit"
        action:@selector(terminate:) keyEquivalent:@"q"];
    [main addItem:quit];

    [NSApp setMainMenu:main];
    printf("DESKTOP-MENU-SET Shell/Terminal\n");
    fflush(stdout);
}

- (void)applicationDidFinishLaunching:(NSNotification *)note
{
    NSRect frame = NSMakeRect(220, 160, 420, 300);

    NSLog(@"DESKTOP-APP-LAUNCHED");
    [self buildMenu];

    _window = [[NSWindow alloc] initWithContentRect:frame
        styleMask:(NSTitledWindowMask | NSClosableWindowMask)
        backing:NSBackingStoreBuffered defer:NO];
    [_window setTitle:@"EdenOS Desktop"];
    [_window center];

    _content = [[DesktopContentView alloc] initWithFrame:
        NSMakeRect(0, 0, frame.size.width, frame.size.height)];
    [_window setContentView:_content];

    _button = [[DesktopButton alloc] initWithFrame:
        NSMakeRect(120, 80, 180, 48)];
    [_button setTitle:@"Click Me"];
    [_button setBezelStyle:NSRoundedBezelStyle];
    [_button setTarget:self];
    [_button setAction:@selector(buttonClicked:)];
    [_content addSubview:_button];

    [_window makeKeyAndOrderFront:nil];
    [_window display];

    /* Geometry hints for the QMP gate only (not app semantics).  The menu
     * bar rects mirror WindowServer's drawMenuBarIntoContext layout
     * (14px start, 18px gap, 13pt Inter). */
    {
        NSRect br = [_button convertRect:[_button bounds] toView:nil];
        NSRect wf = [_window frame];
        NSRect scr = NSMakeRect(wf.origin.x + br.origin.x,
                                wf.origin.y + br.origin.y,
                                br.size.width, br.size.height);
        printf("DESKTOP-BUTTON-RECT %.0f %.0f %.0f %.0f\n",
               scr.origin.x, scr.origin.y, scr.size.width, scr.size.height);
        NSRect wr = [_window frame];
        printf("DESKTOP-WINDOW-RECT %.0f %.0f %.0f %.0f\n",
               wr.origin.x, wr.origin.y, wr.size.width, wr.size.height);
        printf("DESKTOP-WINDOW-NUM %d\n", (int)[_window windowNumber]);
        NSRect bb = [_button convertRect:[_button bounds] toView:nil];
        printf("DESKTOP-BUTTON-BASE %.0f %.0f %.0f %.0f\n",
               bb.origin.x, bb.origin.y, bb.size.width, bb.size.height);
        /* WindowServer places the frame origin at the top-left; this is
         * where the button visually is on the framebuffer (gate hint). */
        printf("DESKTOP-BUTTON-RECT-TOP %.0f %.0f %.0f %.0f\n",
               wr.origin.x + br.origin.x,
               wr.origin.y + wr.size.height - (br.origin.y + br.size.height),
               br.size.width, br.size.height);
        printf("DESKTOP-SCREEN-H %.0f\n",
               [[NSScreen mainScreen] frame].size.height);
        NSArray *titles = [[NSApp mainMenu] itemArray];
        NSFont *normal = [NSFont systemFontOfSize:13.0f];
        NSFont *bold = [NSFont fontWithName:@"Inter-Medium" size:13.0f];
        if (bold == nil)
            bold = normal;
        CGFloat x = 14.0f;
        for (NSUInteger i = 0; i < [titles count]; ++i) {
            NSString *t = [[titles objectAtIndex:i] title];
            NSDictionary *a = [NSDictionary dictionaryWithObjectsAndKeys:
                (i == 0 ? bold : normal), NSFontAttributeName, nil];
            NSSize sz = [[[NSAttributedString alloc] initWithString:t
                attributes:a] size];
            printf("DESKTOP-MENUBAR-RECT %s %.0f %.0f %.0f 24\n",
                   [t UTF8String], x, 0.0, sz.width);
            x += sz.width + 18.0f;
        }
    }

    printf("DESKTOP-APP-READY\n");
    fflush(stdout);

    if ([[[NSProcessInfo processInfo] arguments] containsObject:@"--selftest"]) {
        [self performSelector:@selector(buttonClicked:) withObject:_button
                   afterDelay:0.5];
        [self performSelector:@selector(openTerminal:) withObject:nil
                   afterDelay:1.0];
        [self performSelector:@selector(selftestDone) withObject:nil
                   afterDelay:3.0];
    }
}

- (void)selftestDone
{
    printf("DESKTOP-SELFTEST-DONE\n");
    fflush(stdout);
    [NSApp terminate:nil];
}

- (void)buttonClicked:(id)sender
{
    _clicks++;
    /* Monotonic feedback: stay orange after the first click (a toggle
     * would return to blue when a focus+press click pair lands). */
    [_content setState:1];
    /* setNeedsDisplay alone does not flush a surface update in this
     * AppKit; draw synchronously like the launch path does. */
    [_window display];
    printf("DESKTOP-BUTTON-DISPLAYED\n");
    fflush(stdout);
    [_button setTitle:[NSString stringWithFormat:@"Clicked %d", _clicks]];
    [_button display];
    printf("DESKTOP-BUTTON-CLICK %d\n", _clicks);
    fflush(stdout);
}

- (void)openTerminal:(id)sender
{
    const char *override = getenv("EDEN_TERMINAL");
    if (!override)
        override = getenv("RAVYN_TERMINAL"); // older name
    NSString *path = override ? [NSString stringWithUTF8String:override]
                              : kTerminalDefaultPath;

    if (![[NSFileManager defaultManager] isExecutableFileAtPath:path]) {
        printf("DESKTOP-TERMINAL-FAIL missing %s\n", [path UTF8String]);
        fflush(stdout);
        return;
    }
    NSTask *task = [[NSTask alloc] init];
    [task setLaunchPath:path];
    if (override == NULL) {
        /* Keep the app's own working directory; the terminal starts the
         * user's shell itself. */
        [task setArguments:[NSArray array]];
    }
    @try {
        [task launch];
        printf("DESKTOP-TERMINAL-START %d\n", (int)[task processIdentifier]);
        fflush(stdout);
    }
    @catch (NSException *e) {
        printf("DESKTOP-TERMINAL-FAIL %s\n", [[e reason] UTF8String]);
        fflush(stdout);
    }
}

- (BOOL)applicationShouldTerminateAfterLastWindowClosed:(NSApplication *)app
{
    return YES;
}
@end

int main(int argc, const char *argv[])
{
    @autoreleasepool {
        NSApplication *app = [NSApplication sharedApplication];
        DesktopAppDelegate *delegate = [[DesktopAppDelegate alloc] init];
        [app setDelegate:delegate];
        [app run];
    }
    return 0;
}
