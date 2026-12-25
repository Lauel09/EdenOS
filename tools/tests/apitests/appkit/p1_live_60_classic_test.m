/* SPDX-License-Identifier: MPL-2.0 */
#import <AppKit/AppKit.h>
#import <stdio.h>

static int gFails = 0;

static void check_cond(const char *name, int ok) {
    printf("CHECK %s: %s\n", name, ok ? "PASS" : "FAIL");
    fflush(stdout);
    if (!ok) {
        gFails++;
    }
}

@interface P1Live60SidebarRowView : NSView {
    NSString *_label;
    NSInteger _drawCount;
    NSInteger _lastTextBytes;
}
- (instancetype)initWithFrame:(NSRect)frame label:(NSString *)label;
- (NSInteger)drawCount;
- (NSInteger)lastTextBytes;
@end

@implementation P1Live60SidebarRowView
- (instancetype)initWithFrame:(NSRect)frame label:(NSString *)label {
    self = [super initWithFrame:frame];
    if (self) {
        _label = [label copy];
        _drawCount = 0;
        _lastTextBytes = 0;
    }
    return self;
}

- (void)dealloc {
    [_label release];
    [super dealloc];
}

- (NSInteger)drawCount {
    return _drawCount;
}

- (NSInteger)lastTextBytes {
    return _lastTextBytes;
}

- (void)viewDidChangeEffectiveAppearance {
    [self setNeedsDisplay:YES];
}

- (void)drawRect:(NSRect)dirtyRect {
    (void)dirtyRect;
    NSRect bounds = [self bounds];

    [[NSColor windowBackgroundColor] setFill];
    NSRectFill(bounds);

    NSFont *regular = [NSFont systemFontOfSize:13.0];
    NSFont *bold = [NSFont boldSystemFontOfSize:14.0];
    NSFont *small = [NSFont systemFontOfSize:11.0];

    NSDictionary *attrs1 = @{
        NSFontAttributeName : regular,
        NSForegroundColorAttributeName : [NSColor labelColor],
    };
    NSDictionary *attrs2 = @{
        NSFontAttributeName : bold,
        NSForegroundColorAttributeName : [NSColor controlTextColor],
    };
    NSDictionary *attrs3 = @{
        NSFontAttributeName : small,
        NSForegroundColorAttributeName : [NSColor secondaryLabelColor],
    };

    NSString *line1 = _label ? _label : @"Sidebar Row";
    NSString *line2 = @"Appearance Theme Family: Modern / Classic 0123456789";
    NSString *line3 = @"ABCDEFGHIJKLMNOPQRSTUVWXYZ abcdefghijklmnopqrstuvwxyz";

    [line1 drawInRect:NSMakeRect(10, bounds.size.height - 26, bounds.size.width - 20, 20)
        withAttributes:attrs2];
    [line2 drawInRect:NSMakeRect(10, bounds.size.height - 50, bounds.size.width - 20, 20)
        withAttributes:attrs1];
    [line3 drawInRect:NSMakeRect(10, bounds.size.height - 72, bounds.size.width - 20, 18)
        withAttributes:attrs3];

    NSSize sz1 = [line1 sizeWithAttributes:attrs2];
    NSSize sz2 = [line2 sizeWithAttributes:attrs1];
    if (sz1.width > 0.0 && sz2.width > 0.0) {
        _lastTextBytes = (NSInteger)([line1 length] + [line2 length] + [line3 length]);
    }
    _drawCount++;
}
@end

static NSWindow *make_text_window(NSRect rect, NSString *title,
                                  P1Live60SidebarRowView **outRowView) {
    NSUInteger style =
        NSWindowStyleMaskTitled | NSWindowStyleMaskClosable | NSWindowStyleMaskResizable;
    NSWindow *win = [[NSWindow alloc] initWithContentRect:rect
                                                styleMask:style
                                                  backing:NSBackingStoreBuffered
                                                    defer:NO];
    [win setReleasedWhenClosed:NO];
    [win setTitle:title];

    NSView *cv = [win contentView];
    P1Live60SidebarRowView *row = [[P1Live60SidebarRowView alloc]
        initWithFrame:NSMakeRect(0, 40, rect.size.width, rect.size.height - 40)
                label:title];
    [cv addSubview:row];

    NSTextField *tf =
        [[NSTextField alloc] initWithFrame:NSMakeRect(12, 8, rect.size.width - 24, 24)];
    [tf setBezeled:NO];
    [tf setDrawsBackground:NO];
    [tf setEditable:NO];
    [tf setSelectable:NO];
    [tf setFont:[NSFont systemFontOfSize:13.0]];
    [tf setStringValue:[NSString stringWithFormat:@"%@ — TextField", title]];
    [cv addSubview:tf];
    [tf release];

    [win orderFront:nil];
    if (outRowView) {
        *outRowView = row;
    }
    return win;
}

int main(void) {
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    [NSApplication sharedApplication];
    [NSApp finishLaunching];

    P1Live60SidebarRowView *row1 = nil;
    P1Live60SidebarRowView *row2 = nil;
    NSWindow *win1 = make_text_window(NSMakeRect(80, 120, 380, 160), @"Atlas Sidebar", &row1);
    NSWindow *win2 = make_text_window(NSMakeRect(480, 120, 420, 180), @"System Settings", &row2);

    /* Initial display pass */
    [win1 setViewsNeedDisplay:YES];
    [win1 display];
    if ([row1 drawCount] == 0) {
        [row1 display];
    }
    [win2 setViewsNeedDisplay:YES];
    [win2 display];
    if ([row2 drawCount] == 0) {
        [row2 display];
    }

    check_cond("initial_redraw_completed", [row1 drawCount] >= 1 && [row2 drawCount] >= 1);

    NSAppearance *aqua = [NSAppearance appearanceNamed:NSAppearanceNameAqua];
    NSAppearance *darkAqua = [NSAppearance appearanceNamed:NSAppearanceNameDarkAqua];
    NSString *initName = [[win1 effectiveAppearance] name];
    BOOL initIsDark = (initName != nil && [initName isEqualToString:NSAppearanceNameDarkAqua]);
    NSArray *cycle = initIsDark ? @[ aqua, darkAqua ] : @[ darkAqua, aqua ];

    const int iterations = 20;
    int appearanceMatched = 1;
    int redrawsAdvanced = 1;
    int textMeasured = 1;
    SEL notifySel = NSSelectorFromString(@"_notifyEffectiveAppearanceChanged");
    SEL macOracleSel = NSSelectorFromString(@"_invalidateWindowAppearances");

    for (int i = 0; i < iterations; i++) {
        NSAutoreleasePool *iterPool = [[NSAutoreleasePool alloc] init];
        NSAppearance *target = [cycle objectAtIndex:(NSUInteger)(i % [cycle count])];
        NSInteger prev1 = [row1 drawCount];
        NSInteger prev2 = [row2 drawCount];

        [NSApp setAppearance:target];

        if ([NSApp respondsToSelector:notifySel]) {
            [NSApp performSelector:notifySel];
            /* Drain the main runloop/queue so the coalesced main-queue hop lands. */
            [[NSRunLoop mainRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.05]];
            [[NSRunLoop mainRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.05]];
        } else if ([NSApp respondsToSelector:macOracleSel]) {
            /* Apple macOS host oracle: _notifyEffectiveAppearanceChanged is
             * Eden-private; propagate via NSWindow appearance and flush only
             * views marked dirty by viewDidChangeEffectiveAppearance. */
            [win1 setAppearance:target];
            [win2 setAppearance:target];
            [[NSRunLoop mainRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.05]];
            [row1 displayIfNeeded];
            [row2 displayIfNeeded];
        } else {
            /* Hard fail if _notifyEffectiveAppearanceChanged is missing on EdenOS. */
            redrawsAdvanced = 0;
        }

        NSAppearance *eff1 = [win1 effectiveAppearance];
        NSAppearance *eff2 = [win2 effectiveAppearance];
        if (!eff1 || !eff2 || ![[eff1 name] isEqualToString:[target name]] ||
            ![[eff2 name] isEqualToString:[target name]]) {
            appearanceMatched = 0;
        }
        if ([row1 drawCount] <= prev1 || [row2 drawCount] <= prev2) {
            redrawsAdvanced = 0;
        }
        if ([row1 lastTextBytes] <= 0 || [row2 lastTextBytes] <= 0) {
            textMeasured = 0;
        }
        [iterPool drain];
    }

    check_cond("appearance_toggles_matched", appearanceMatched);
    check_cond("appearance_toggles_redraws_completed", redrawsAdvanced);
    check_cond("appearance_toggles_text_output_valid", textMeasured);
    check_cond("appearance_toggles_total_draws",
               [row1 drawCount] >= iterations + 1 && [row2 drawCount] >= iterations + 1);

    [win1 close];
    [win2 close];
    [row1 release];
    [row2 release];
    [win1 release];
    [win2 release];

    printf("SUMMARY: FAILS=%d\n", gFails);
    fflush(stdout);
    [pool drain];
    return gFails == 0 ? 0 : 1;
}
