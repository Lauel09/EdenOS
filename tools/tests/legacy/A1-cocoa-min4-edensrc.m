/*
 * EdenOS — derived from ravynOS (2021-2026, ravynOS Project).
 * EdenOS modifications: Copyright (C) 2026 Siddharth Upadhyay.
 * Licensed under this file's existing license terms.
 */

#import <AppKit/AppKit.h>
#include <stdio.h>
static void st(const char*s){printf("A1M2-%s\n",s);fflush(stdout);}
@interface D : NSObject
@property (nonatomic, strong) NSWindow *w;
@end
@implementation D
- (void)applicationDidFinishLaunching:(NSNotification *)n {
  (void)n; st("delegate-callback"); [self go]; st("delegate-callback-done");
  [self performSelector:@selector(byebye) withObject:nil afterDelay:3.0];
}
- (void)byebye { st("bye"); [NSApp terminate:nil]; }
- (void)go {
  st("before-init");
  self.w = [[NSWindow alloc] initWithContentRect:NSMakeRect(450,300,300,200)
        styleMask:NSTitledWindowMask backing:NSBackingStoreBuffered defer:NO];
  st("after-init");
  [self.w setContentView:[[NSView alloc] initWithFrame:NSMakeRect(0,0,300,200)]];
  st("after-content");
  [self.w makeKeyAndOrderFront:nil];
  st("after-order");
  [self.w display];
  st("after-display");
}
@end
int main(void){
  @autoreleasepool {
    NSApplication *app=[NSApplication sharedApplication];
    D *d=[D new];
    [app setDelegate:d];
    st("launch");
    (void)d;
    st("before-run");
    [app run];
    st("exit");
  }
  return 0;
}
