/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
#import <Foundation/Foundation.h>

extern NSString *const NSAboutPanelOptionApplicationName;
extern NSString *const NSAboutPanelOptionApplicationIcon;
extern NSString *const NSAboutPanelOptionCredits;
extern NSString *const NSWindowDidBecomeMainNotification;
extern NSString *const NSApplicationDidChangeScreenParametersNotification;

int main(void) {
    @autoreleasepool {
        if (![NSAboutPanelOptionApplicationName isEqualToString:@"ApplicationName"])
            return 1;
        if (![NSAboutPanelOptionApplicationIcon isEqualToString:@"ApplicationIcon"])
            return 2;
        if (![NSWindowDidBecomeMainNotification
                isEqualToString:@"NSWindowDidBecomeMainNotification"])
            return 3;
        if (![NSApplicationDidChangeScreenParametersNotification
                isEqualToString:@"NSApplicationDidChangeScreenParametersNotification"])
            return 4;
        if (![NSAboutPanelOptionCredits isEqualToString:@"Credits"])
            return 6;
        printf("PASS appkit_constants_probe\n");
    }
    return 0;
}
