/*
 * Z0 menu-bar gate app.  Sets an AppKit main menu and checks that WindowServer
 * draws it in the single global menu bar at the top of the screen.  Prints
 * markers on the serial console so xnu-boot can key the screendump on them.
 * No window is needed: Apple's menu bar spans the display independently.
 */
#import <Foundation/Foundation.h>
#import <AppKit/AppKit.h>
#include <stdio.h>
#include <unistd.h>

int main(void) {
    @autoreleasepool {
        NSApplication *app = [NSApplication sharedApplication];

        /* setMainMenu: inserts the app-name (Apple) item at index 0. */
        NSMenu *menu = [[NSMenu alloc] initWithTitle:@"MainMenu"];
        [menu addItemWithTitle:@"File" action:NULL keyEquivalent:@""];
        [menu addItemWithTitle:@"Edit" action:NULL keyEquivalent:@""];
        [menu addItemWithTitle:@"View" action:NULL keyEquivalent:@""];
        [app setMainMenu:menu];
        printf("Z0-MENU-SET\n"); fflush(stdout);

        sleep(15);
        printf("Z0-MENU-DONE\n"); fflush(stdout);
    }
    return 0;
}
