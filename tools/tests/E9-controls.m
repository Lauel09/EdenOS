/*
 * E9 stretch: a second unmodified host-built AppKit app.  Built on the host
 * with Apple's SDK for x86_64 and run unchanged in the guest.  It shows a
 * real NSWindow with an NSButton and an NSTextField; a real QEMU PS/2 click
 * on the button changes the field's string value.
 *
 * Uses -[NSApplication run] and -performSelector:afterDelay: exactly like
 * tools/tests/D5-hostbin/d5appkit.m.  Deliberately does not mention NSDate or
 * NSRunLoop: SDK 26 emits load-time class references for those from
 * CoreFoundation, while the guest (XNU 19.6.0 vintage) places them in
 * Foundation, so such a host binary cannot launch unchanged.
 *
 * The stage prints prove how far the app got; the catalog prints distinguish
 * a missing color catalog from a control drawing abort.
 */
#import <AppKit/AppKit.h>
#include <stdio.h>
#include <stdlib.h>

@interface E9ControlsView : NSView
@end
@implementation E9ControlsView
- (void)drawRect:(NSRect)r
{
    [[NSColor colorWithCalibratedWhite:1.0 alpha:1.0] setFill];
    NSRectFill(r);
}
@end

@interface E9ControlsDelegate : NSObject <NSApplicationDelegate>
@property (nonatomic, strong) NSWindow *window;
@property (nonatomic, strong) NSTextField *field;
@end
@implementation E9ControlsDelegate
- (void)pressed:(id)sender
{
    (void)sender;
    printf("E9CTL-PRESSED\n");
    fflush(stdout);
    [self.field setStringValue:@"clicked"];
    [self.field display];
    printf("E9CTL-EDIT=clicked\n");
    fflush(stdout);
}
- (void)finish:(id)sender
{
    (void)sender;
    printf("E9CTL-DONE\n");
    fflush(stdout);
    [NSApp terminate:nil];
}
/* Host reference hook: the same unmodified binary, run on the Mac with
 * E9CTL_AUTOCLICK=1, performs the click with AppKit instead of QEMU PS/2. */
- (void)autoClick:(id)sender
{
    [sender performClick:nil];
}
- (void)applicationDidFinishLaunching:(NSNotification *)note
{
    (void)note;
    printf("E9CTL:step=begin\n"); fflush(stdout);

    NSArray *lists = [NSColorList availableColorLists];
    printf("E9CTL:colorlists=%s\n",
           [[[lists valueForKey:@"name"] description] UTF8String]);
    fflush(stdout);
    printf("E9CTL:systemlist=%p\n", [NSColorList colorListNamed:@"System"]);
    fflush(stdout);
    NSColor *cc = [NSColor controlColor];
    printf("E9CTL:controlcolor=%p\n", cc);
    fflush(stdout);

    self.window = [[NSWindow alloc]
        initWithContentRect:NSMakeRect(450, 300, 300, 200)
                  styleMask:NSWindowStyleMaskTitled
                    backing:NSBackingStoreBuffered defer:NO];
    if (self.window == nil) { printf("E9CTL-WIN-FAIL\n"); fflush(stdout);
                              [NSApp terminate:nil]; return; }
    [self.window setTitle:@"E9 Controls"];

    E9ControlsView *content = [[E9ControlsView alloc]
        initWithFrame:NSMakeRect(0, 0, 300, 200)];
    [self.window setContentView:content];
    printf("E9CTL:step=content\n"); fflush(stdout);

    self.field = [[NSTextField alloc]
        initWithFrame:NSMakeRect(20, 110, 200, 30)];
    [self.field setStringValue:@"before"];
    [self.field setBezeled:YES];
    [self.field setEditable:NO];
    [content addSubview:self.field];
    printf("E9CTL:step=field\n"); fflush(stdout);

    NSButton *button = [[NSButton alloc]
        initWithFrame:NSMakeRect(20, 20, 200, 60)];
    [button setTitle:@"Push Me"];
    [button setButtonType:NSButtonTypeMomentaryPushIn];
    [button setTarget:self];
    [button setAction:@selector(pressed:)];
    [content addSubview:button];
    printf("E9CTL:step=button\n"); fflush(stdout);

    if (getenv("E9CTL_AUTOCLICK"))
        [self performSelector:@selector(autoClick:) withObject:button
                  afterDelay:2.0];
    [self.window makeKeyAndOrderFront:nil];
    [self.window display];
    printf("E9CTL-READY\n"); fflush(stdout);
    [self performSelector:@selector(finish:) withObject:nil
              afterDelay:getenv("E9CTL_QUICK") ? 4.0 : 25.0];
}
@end

int main(void)
{
    @autoreleasepool {
        NSApplication *app = [NSApplication sharedApplication];
        E9ControlsDelegate *delegate = [E9ControlsDelegate new];
        [app setDelegate:delegate];
        [app run];
        printf("E9CTL-ENDMAIN\n"); fflush(stdout);
    }
    return 0;
}
