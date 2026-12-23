#import "NSNibAXRelationshipConnector.h"
#import <AppKit/NSAccessibility.h>
#import <Foundation/NSArray.h>
#import <Foundation/NSString.h>

@implementation NSNibAXRelationshipConnector

- (BOOL)_isAXConnector {
    return YES;
}

- (void)establishConnection {
    id src = [self source];
    id dst = [self destination];
    NSString *lbl = [self label];

    if (src == nil || dst == nil || lbl == nil) {
        return;
    }
    if (![src respondsToSelector:@selector(accessibilitySetOverrideValue:forAttribute:)]) {
        return;
    }
    if ([src respondsToSelector:@selector(accessibilityIsIgnored)] &&
        [src accessibilityIsIgnored]) {
        return;
    }
    if ([dst respondsToSelector:@selector(accessibilityIsIgnored)] &&
        [dst accessibilityIsIgnored]) {
        return;
    }

    if ([lbl isEqualToString:NSAccessibilityTitleUIElementAttribute]) {
        [src accessibilitySetOverrideValue:dst
                              forAttribute:NSAccessibilityTitleUIElementAttribute];
    } else if ([lbl isEqualToString:NSAccessibilityLinkedUIElementsAttribute]) {
        [src accessibilitySetOverrideValue:[NSArray arrayWithObject:dst]
                              forAttribute:NSAccessibilityLinkedUIElementsAttribute];
    }
}

@end
