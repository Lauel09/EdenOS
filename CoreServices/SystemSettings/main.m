/* SPDX-License-Identifier: MPL-2.0 */
#import <Cocoa/Cocoa.h>
#import "SSAppController.h"

int main(int argc, const char *argv[]) {
    @autoreleasepool {
        setvbuf(stdout, NULL, _IOLBF, 0);

        BOOL headlessSmoke = NO;
        SSAppController *controller = [[SSAppController alloc] init];

        for (int i = 1; i < argc; i++) {
            NSString *arg = [NSString stringWithUTF8String:argv[i]];
            if (([arg isEqualToString:@"--pane"] || [arg isEqualToString:@"--url"]) && i + 1 < argc) {
                controller.initialPaneIdentifier = [NSString stringWithUTF8String:argv[++i]];
            } else if ([arg hasPrefix:@"--pane="]) {
                controller.initialPaneIdentifier = [arg substringFromIndex:7];
            } else if ([arg hasPrefix:@"--url="]) {
                controller.initialPaneIdentifier = [arg substringFromIndex:6];
            } else if ([arg hasPrefix:@"x-apple.systempreferences:"]) {
                controller.initialPaneIdentifier = arg;
            } else if ([arg isEqualToString:@"--smoke-test"]) {
                controller.smokeTestMode = YES;
            } else if ([arg isEqualToString:@"--smoke-test-headless"]) {
                headlessSmoke = YES;
            }
        }

        NSApplication *app = [NSApplication sharedApplication];
        if (headlessSmoke) {
            [app setActivationPolicy:NSApplicationActivationPolicyProhibited];
            return [controller runSmokeTestSync];
        }

        [app setActivationPolicy:NSApplicationActivationPolicyRegular];
        [app setDelegate:controller];
        [app run];
    }
    return 0;
}
