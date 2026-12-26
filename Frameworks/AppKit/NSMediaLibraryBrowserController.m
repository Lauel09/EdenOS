/*
 * SPDX-License-Identifier: MPL-2.0
 * Contributor name: Siddharth Upadhyay
 * Contributor email: siddharthu333@gmail.com
 * Year: 2026
 */
/* NSMediaLibraryBrowserController implementation. */
#import "NSMediaLibraryBrowserController.h"

@implementation NSMediaLibraryBrowserController {
    BOOL _visible;
    CGRect _frame;
    NSMediaLibrary _mediaLibraries;
}

+ (NSMediaLibraryBrowserController *)sharedMediaLibraryBrowserController {
    static NSMediaLibraryBrowserController *shared = nil;
    @synchronized(self) {
        if (shared == nil)
            shared = [[self alloc] init];
    }
    return shared;
}

- (BOOL)isVisible {
    return _visible;
}

- (void)setVisible:(BOOL)visible {
    _visible = visible ? YES : NO;
}

- (CGRect)frame {
    return _frame;
}

- (void)setFrame:(CGRect)frame {
    _frame = frame;
}

- (NSMediaLibrary)mediaLibraries {
    return _mediaLibraries;
}

- (void)setMediaLibraries:(NSMediaLibrary)mediaLibraries {
    _mediaLibraries = mediaLibraries;
}

- (void)togglePanel:(id)sender {
    (void)sender;
    _visible = !_visible;
}

@end
