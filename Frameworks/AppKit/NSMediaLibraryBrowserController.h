/* SPDX-License-Identifier: MPL-2.0 */
/* NSMediaLibraryBrowserController — state for the floating media browser panel. */
#ifndef EDEN_NS_MEDIA_LIBRARY_BROWSER_CONTROLLER_H
#define EDEN_NS_MEDIA_LIBRARY_BROWSER_CONTROLLER_H

#import <Foundation/Foundation.h>
#import <CoreGraphics/CoreGraphics.h>

NS_ASSUME_NONNULL_BEGIN

typedef NS_OPTIONS(NSUInteger, NSMediaLibrary) {
    NSMediaLibraryAudio = 1 << 0,
    NSMediaLibraryImage = 1 << 1,
    NSMediaLibraryMovie = 1 << 2,
};

@interface NSMediaLibraryBrowserController : NSObject

+ (NSMediaLibraryBrowserController *)sharedMediaLibraryBrowserController;

@property (getter=isVisible) BOOL visible;
@property CGRect frame;
@property NSMediaLibrary mediaLibraries;

- (void)togglePanel:(nullable id)sender;

@end

NS_ASSUME_NONNULL_END

#endif /* EDEN_NS_MEDIA_LIBRARY_BROWSER_CONTROLLER_H */
