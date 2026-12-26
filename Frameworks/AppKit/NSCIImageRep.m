/* SPDX-License-Identifier: MPL-2.0 */
/* NSCIImageRep implementation. */
#import "NSCIImageRep.h"
#import <AppKit/NSBitmapImageRep.h>

@implementation NSCIImageRep {
    CIImage *_ciImage;
}

+ (instancetype)imageRepWithCIImage:(CIImage *)image {
    return [[[self alloc] initWithCIImage:image] autorelease];
}

- (instancetype)initWithCIImage:(CIImage *)image {
    self = [super init];
    if (self != nil) {
        _ciImage = [image retain];
        if (image != nil)
            [self setSize:[image extent].size];
        else
            [self setSize:NSZeroSize];
    }
    return self;
}

- (void)dealloc {
    [_ciImage release];
    [super dealloc];
}

- (CIImage *)CIImage {
    return _ciImage;
}

- (BOOL)draw {
    return _ciImage != nil;
}

@end

@implementation CIImage (CIImageRepAdditions)

- (instancetype)initWithBitmapImageRep:(NSBitmapImageRep *)bitmapImageRep {
    return [self initWithCGImage:[bitmapImageRep CGImage]];
}

@end
