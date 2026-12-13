// compat_cocoa -- A15 host-SDK-built Cocoa app (window gate shared with A14).
//
// Same API surface as A14's a14wsclient (which is built against our SDK),
// but compiled here with the real macOS SDK so every class/selector the
// binary needs is Apple's. The compositor must draw the green content view.
// Markers: A15-COCOA-APP-OK, A15-COCOA-WIN-OK, A15-COCOA-DRAW-OK,
// A15-COCOA-WINDOW-OK (ordered front, entering the run loop).
//
// A19 extension (additive, A15 markers/geometry unchanged): an AppKit
// main menu (Shell > Terminal, Cmd-T), the NSButton wired to a visible
// state change (content green -> orange, title "Clicked n"), and the
// Terminal item opening a second window that runs /bin/sh -i on a pty in
// an NSTextView (fallback custom draw view if NSTextView is nil).
// --a19-selftest drives the same actions programmatically (prog=1
// markers) for the BULKTEST phase that does not depend on QMP input
// delivery; real input takes the identical code paths with prog=0.
#import <Foundation/Foundation.h>
#import <AppKit/AppKit.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <util.h>
#include <termios.h>
#include <sys/ioctl.h>

@interface A19ContentView : NSView
{
    int _state;
}
- (void)setState:(int)state;
@end

@interface A19Controller : NSObject
{
@public
    NSWindow *_win;
    A19ContentView *_content;
    NSButton *_button;
    NSWindow *_termWin;
    NSView *_termView;
    NSTextView *_textView;
    NSMutableString *_buffer;
    int _master;
    pid_t _shellPid;
    int _clicks;
    int _prog;
    BOOL _loggedEchoHi;
    NSString *_lastWriteSrc;
    NSTimer *_pollTimer;
    NSRect _lastTermFrame;
    BOOL _termFrameInit;
}
- (void)buildMenu;
- (void)printRects;
- (void)buttonClicked:(id)sender;
- (void)openTerminal:(id)sender;
- (void)pollPty:(NSTimer *)timer;
- (void)writePty:(NSString *)text src:(NSString *)src;
- (void)termKeyDown:(NSString *)chars;
- (BOOL)writePtyLogged:(NSString *)chars;
- (NSString *)bufferString;
- (void)selftestStep1;
- (void)selftestStep2;
- (void)selftestStep3;
@end

static A19Controller *gCtl;

@interface A19TermView : NSTextView
@end

@implementation A19TermView
- (void)keyDown:(NSEvent *)event
{
    NSString *chars = [event characters];
    /* The shell echoes via the pty, so intercept instead of inserting. */
    if (![gCtl writePtyLogged:chars])
        [super keyDown:event];
}
@end

@interface A19FallbackView : NSView
@end

@implementation A19FallbackView
- (void)drawRect:(NSRect)rect
{
    static int logged = 0;
    [[NSColor colorWithCalibratedRed:0.98 green:0.98 blue:0.98 alpha:1.0]
        setFill];
    NSRectFill(rect);
    NSString *buf = [gCtl bufferString];
    NSArray *lines = [buf componentsSeparatedByString:@"\n"];
    NSFont *font = [NSFont systemFontOfSize:12.0f];
    NSDictionary *attrs = [NSDictionary dictionaryWithObject:font
                                                     forKey:NSFontAttributeName];
    CGFloat y = [self bounds].size.height - 20.0f;
    for (NSString *line in lines) {
        if (y < 4.0f)
            break;
        if ([line length])
            [line drawAtPoint:NSMakePoint(8.0f, y) withAttributes:attrs];
        y -= 16.0f;
    }
    if (!logged) {
        logged = 1;
        printf("A19-TERMVIEW-DRAW-OK\n");
        fflush(stdout);
    }
}
@end

@implementation A19ContentView
- (void)setState:(int)state
{
    _state = state;
    [self setNeedsDisplay:YES];
}
- (void)drawRect:(NSRect)r
{
    static int logged = 0;
    if (_state == 0)
        [[NSColor colorWithCalibratedRed:0.05 green:0.75 blue:0.15 alpha:1.0]
            setFill];
    else
        [[NSColor colorWithCalibratedRed:0.80 green:0.45 blue:0.10 alpha:1.0]
            setFill];
    NSRectFill(r);
    if (!logged) {
        logged = 1;
        printf("A15-COCOA-DRAW-OK\n");
        fflush(stdout);
    }
}
@end

@implementation A19Controller

- (void)buildMenu
{
    NSMenu *main = [[NSMenu alloc] initWithTitle:@"MainMenu"];
    NSMenuItem *shellItem = [[NSMenuItem alloc] initWithTitle:@"Shell"
        action:NULL keyEquivalent:@""];
    NSMenu *shell = [[NSMenu alloc] initWithTitle:@"Shell"];
    NSMenuItem *term = [[NSMenuItem alloc] initWithTitle:@"Terminal"
        action:@selector(openTerminal:) keyEquivalent:@"t"];
    [term setTarget:self];
    if ([term respondsToSelector:@selector(setKeyEquivalentModifierMask:)])
        [term setKeyEquivalentModifierMask:NSEventModifierFlagCommand];
    [shell addItem:term];
    [shellItem setSubmenu:shell];
    [main addItem:shellItem];
    NSMenuItem *quit = [[NSMenuItem alloc] initWithTitle:@"Quit"
        action:@selector(terminate:) keyEquivalent:@"q"];
    [main addItem:quit];
    [NSApp setMainMenu:main];
    NSArray *items = [[NSApp mainMenu] itemArray];
    NSString *first = [items count] ? [[items objectAtIndex:0] title] : @"?";
    printf("A19-MENU-OK items=%lu first=%s\n", (unsigned long)[items count],
           [first UTF8String]);
    fflush(stdout);
}

- (void)printRects
{
    NSRect br = [_button frame];
    NSRect wr = [_win frame];
    CGFloat sh = [[NSScreen mainScreen] frame].size.height;
    printf("A19-BUTTON-FRAME %.0f %.0f %.0f %.0f %.0f %.0f %.0f %.0f\n",
           wr.origin.x, wr.origin.y, wr.size.width, wr.size.height,
           br.origin.x, br.origin.y, br.size.width, br.size.height);
    printf("A19-BUTTON-RECT-TOP %.0f %.0f %.0f %.0f\n",
           wr.origin.x + br.origin.x,
           sh - wr.origin.y - br.origin.y - br.size.height,
           br.size.width, br.size.height);
    printf("A19-SCREEN-H %.0f\n",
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
        printf("A19-MENUBAR-RECT %s %.0f %.0f %.0f 24\n",
               [t UTF8String], x, 0.0, sz.width);
        x += sz.width + 18.0f;
    }
    fflush(stdout);
}

- (void)buttonClicked:(id)sender
{
    _clicks++;
    [_content setState:(_clicks & 1)];
    [_button setTitle:[NSString stringWithFormat:@"Clicked %d", _clicks]];
    [_button display];
    [_content display];
    if (_win)
        [_win display];
    printf("A19-BUTTON-CLICK %d prog=%d\n", _clicks, _prog);
    fflush(stdout);
}

- (NSString *)bufferString
{
    return _buffer ? _buffer : @"";
}

- (BOOL)writePtyLogged:(NSString *)chars
{
    if (_master < 0 || [chars length] == 0)
        return NO;
    [self termKeyDown:chars];
    return YES;
}

- (void)termKeyDown:(NSString *)chars
{
    if ([chars characterAtIndex:0] == '\n' || [chars characterAtIndex:0] == '\r')
        [self writePty:@"\r" src:@"keyDown"];
    else
        [self writePty:chars src:@"keyDown"];
    if ([chars length] <= 4) {
        printf("A19-TERM-KEY %s\n", [chars UTF8String]);
        fflush(stdout);
    }
}

- (void)writePty:(NSString *)text src:(NSString *)src
{
    if (_master < 0)
        return;
    _lastWriteSrc = src;
    const char *s = [text UTF8String];
    size_t len = strlen(s), off = 0;
    while (off < len) {
        ssize_t n = write(_master, s + off, len - off);
        if (n <= 0)
            break;
        off += (size_t)n;
    }
}

- (void)checkEchoHi
{
    if (_loggedEchoHi)
        return;
    NSArray *lines = [_buffer componentsSeparatedByString:@"\n"];
    for (NSString *line in lines) {
        NSString *t = [line stringByTrimmingCharactersInSet:
            [NSCharacterSet whitespaceAndNewlineCharacterSet]];
        if ([t isEqualToString:@"hi"]) {
            _loggedEchoHi = YES;
            printf("A19-TERM-ECHO-HI src=%s\n",
                   _lastWriteSrc ? [_lastWriteSrc UTF8String] : "?");
            NSString *flat = [[_buffer stringByReplacingOccurrencesOfString:@"\r"
                withString:@"~"] stringByReplacingOccurrencesOfString:@"\n"
                withString:@"|"];
            if ([flat length] > 200)
                flat = [flat substringFromIndex:[flat length] - 200];
            printf("A19-TERMBUF %s\n", [flat UTF8String]);
            fflush(stdout);
            break;
        }
    }
}

- (void)pollPty:(NSTimer *)timer
{
    char chunk[1024];
    ssize_t n;
    BOOL grew = NO;
    while ((n = read(_master, chunk, sizeof(chunk))) > 0) {
        NSString *s = [[NSString alloc] initWithBytes:chunk length:(NSUInteger)n
            encoding:NSUTF8StringEncoding];
        if (s) {
            [_buffer appendString:s];
            grew = YES;
        }
        if (n < (ssize_t)sizeof(chunk))
            break;
    }
    if (_termWin && [_termWin respondsToSelector:@selector(frame)]) {
        NSRect fr = [_termWin frame];
        if (_termFrameInit) {
            if (!NSEqualPoints(fr.origin, _lastTermFrame.origin))
                printf("A22-WIN-MOVED Terminal %.0f %.0f %.0f %.0f\n",
                       fr.origin.x, fr.origin.y, fr.size.width, fr.size.height);
            if (!NSEqualSizes(fr.size, _lastTermFrame.size))
                printf("A22-WIN-RESIZED Terminal %.0f %.0f %.0f %.0f\n",
                       fr.origin.x, fr.origin.y, fr.size.width, fr.size.height);
            fflush(stdout);
        }
        _lastTermFrame = fr;
        _termFrameInit = YES;
    }
    if (!grew)
        return;
    if (_textView) {
        [_textView setString:_buffer];
        if ([_textView respondsToSelector:@selector(scrollRangeToVisible:)])
            [_textView scrollRangeToVisible:
                NSMakeRange([_buffer length], 0)];
    } else if (_termView) {
        [_termView setNeedsDisplay:YES];
    }
    [self checkEchoHi];
}

- (BOOL)spawnShell
{
    int master = -1, slave = -1;
    struct winsize ws;
    memset(&ws, 0, sizeof(ws));
    ws.ws_row = 24;
    ws.ws_col = 80;
    if (openpty(&master, &slave, NULL, NULL, &ws) != 0) {
        printf("A19-TERM-SPAWN-FAIL openpty errno=%d\n", errno);
        fflush(stdout);
        return NO;
    }
    pid_t pid = fork();
    if (pid == 0) {
        close(master);
        setsid();
        ioctl(slave, TIOCSCTTY, 0);
        dup2(slave, 0);
        dup2(slave, 1);
        dup2(slave, 2);
        if (slave > 2)
            close(slave);
        setenv("TERM", "vt100", 1);
        execl("/bin/sh", "/bin/sh", "-i", (char *)NULL);
        _exit(127);
    }
    close(slave);
    if (pid < 0) {
        printf("A19-TERM-SPAWN-FAIL fork errno=%d\n", errno);
        fflush(stdout);
        close(master);
        return NO;
    }
    int flags = fcntl(master, F_GETFL, 0);
    if (flags >= 0)
        fcntl(master, F_SETFL, flags | O_NONBLOCK);
    _master = master;
    _shellPid = pid;
    _buffer = [NSMutableString string];
    _lastWriteSrc = @"spawn";
    printf("A19-TERM-SPAWNED pid=%d\n", (int)pid);
    fflush(stdout);
    return YES;
}

- (void)openTerminal:(id)sender
{
    if (_termWin) {
        [_termWin makeKeyAndOrderFront:nil];
        printf("A19-TERM-OPEN pid=%d prog=%d existing\n", (int)_shellPid, _prog);
        fflush(stdout);
        return;
    }
    printf("A19-TERM-CREATE-BEGIN prog=%d\n", _prog);
    fflush(stdout);
    if (![self spawnShell])
        return;
    _termWin = [[NSWindow alloc]
        initWithContentRect:NSMakeRect(40, 360, 480, 220)
                  styleMask:(NSTitledWindowMask | NSClosableWindowMask |
                           NSResizableWindowMask)
                    backing:NSBackingStoreBuffered defer:NO];
    if (_termWin == nil) {
        printf("A19-TERM-WIN-FAIL\n");
        fflush(stdout);
        return;
    }
    [_termWin setTitle:@"Terminal"];
    NSRect bounds = [[_termWin contentView] bounds];
    _textView = [[A19TermView alloc] initWithFrame:bounds];
    if (_textView) {
        if ([_textView respondsToSelector:@selector(setFont:)])
            [_textView setFont:[NSFont systemFontOfSize:12.0f]];
        [_textView setString:@""];
        _termView = _textView;
        [_termView setAutoresizingMask:(NSViewWidthSizable |
                                        NSViewHeightSizable)];
        printf("A19-TERMVIEW-OK\n");
    } else {
        _termView = [[A19FallbackView alloc] initWithFrame:bounds];
        [_termView setAutoresizingMask:(NSViewWidthSizable |
                                        NSViewHeightSizable)];
        printf("A19-TERMVIEW-FALLBACK\n");
    }
    fflush(stdout);
    [_termWin setContentView:_termView];
    [_termWin makeKeyAndOrderFront:nil];
    if (_textView &&
        [_termWin respondsToSelector:@selector(makeFirstResponder:)])
        [_termWin makeFirstResponder:_textView];
    [_termWin display];
    {
        NSRect vr = [_termView frame];
        NSRect wr = [_termWin frame];
        CGFloat sh = [[NSScreen mainScreen] frame].size.height;
        printf("A19-TERM-FRAME %.0f %.0f %.0f %.0f %.0f %.0f %.0f %.0f\n",
               wr.origin.x, wr.origin.y, wr.size.width, wr.size.height,
               vr.origin.x, vr.origin.y, vr.size.width, vr.size.height);
        printf("A19-TERM-RECT-TOP %.0f %.0f %.0f %.0f\n",
               wr.origin.x + vr.origin.x,
               sh - wr.origin.y - vr.origin.y - vr.size.height,
               vr.size.width, vr.size.height);
    }
    if (_pollTimer)
        [_pollTimer invalidate];
    _pollTimer = [NSTimer scheduledTimerWithTimeInterval:0.1
        target:self selector:@selector(pollPty:) userInfo:nil repeats:YES];
    printf("A19-TERM-OPEN pid=%d prog=%d\n", (int)_shellPid, _prog);
    fflush(stdout);
}

- (void)selftestStep1
{
    _prog = 1;
    [self buttonClicked:_button];
    _prog = 0;
    [self performSelector:@selector(selftestStep2) withObject:nil
               afterDelay:1.5];
}

- (void)selftestStep2
{
    _prog = 1;
    [self openTerminal:nil];
    _prog = 0;
    [self performSelector:@selector(selftestStep3) withObject:nil
               afterDelay:2.0];
}

- (void)selftestStep3
{
    [self writePty:@"echo hi\n" src:@"selftest"];
    printf("A19-TERM-WROTE-ECHO-HI\n");
    fflush(stdout);
}

@end

int main(int argc, const char *argv[])
{
    BOOL selftest = (argc > 1 && strcmp(argv[1], "--a19-selftest") == 0) ||
        (getenv("A19_SELFTEST") != NULL);
    @autoreleasepool {
        printf("A15-COCOA-START\n");
        fflush(stdout);
        NSApplication *app = [NSApplication sharedApplication];
        if (app == nil) {
            printf("A15-COCOA-APP-FAIL\n");
            fflush(stdout);
            return 1;
        }
        printf("A15-COCOA-APP-OK\n");
        fflush(stdout);

        gCtl = [[A19Controller alloc] init];
        [gCtl buildMenu];

        NSWindow *win = [[NSWindow alloc]
            initWithContentRect:NSMakeRect(300, 160, 320, 220)
                      styleMask:NSTitledWindowMask
                        backing:NSBackingStoreBuffered
                          defer:NO];
        if (win == nil) {
            printf("A15-COCOA-WIN-FAIL\n");
            fflush(stdout);
            return 1;
        }
        [win setTitle:@"A15 Cocoa"];
        printf("A15-COCOA-WIN-OK\n");
        fflush(stdout);
        gCtl->_win = win;

        A19ContentView *content =
            [[A19ContentView alloc] initWithFrame:NSMakeRect(0, 0, 320, 220)];
        gCtl->_content = content;
        [win setContentView:content];
        [win makeKeyAndOrderFront:nil];
        [win display];

        printf("A15-COCOA-WINDOW-OK\n");
        fflush(stdout);

        NSButton *button = [[NSButton alloc]
            initWithFrame:NSMakeRect(200, 10, 100, 30)];
        if (button == nil) {
            printf("A15-COCOA-BUTTON-FAIL\n");
        } else {
            [button setTitle:@"A18"];
            [button setBezelStyle:NSRoundedBezelStyle];
            [button setTarget:gCtl];
            [button setAction:@selector(buttonClicked:)];
            [content addSubview:button];
            gCtl->_button = button;
            printf("A15-COCOA-BUTTON-OK\n");
        }
        fflush(stdout);
        [gCtl printRects];
        printf("A19-MAIN-OK\n");
        fflush(stdout);
        if (selftest)
            [gCtl performSelector:@selector(selftestStep1) withObject:nil
                       afterDelay:1.0];
        [app run];
    }
    return 0;
}
