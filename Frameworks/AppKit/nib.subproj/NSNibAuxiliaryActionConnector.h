/* SPDX-License-Identifier: MPL-2.0 */

#import <AppKit/NSNibConnector.h>

@interface NSNibAuxiliaryActionConnector : NSNibConnector {
    NSString *_trigger;
}

- (NSString *)trigger;
- (void)setTrigger:(NSString *)trigger;

@end
