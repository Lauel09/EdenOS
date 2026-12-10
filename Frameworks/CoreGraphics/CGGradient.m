/* CoreGraphics CGGradient.
 *
 * Apple: CGGradientCreateWithColorComponents returns an opaque CGGradientRef
 * holding the caller's CGFloat components and locations (evenly spaced from 0
 * to 1 when locations is NULL).  The ravyn stub returned NULL for every call,
 * so a Mac binary could not create a gradient at all.  This is an original
 * implementation of the public API: scalar CGFloat values are copied, never
 * reinterpreted as Onyx2D's float.  No Apple binary was inspected.
 */
#import <CoreFoundation/CFArray.h>
#import <CoreGraphics/CGGradient.h>
#import <CoreGraphics/CGColor.h>
#import <Foundation/NSObject.h>
#import <Foundation/NSString.h>
#include <stdlib.h>
#include <string.h>

@interface CGGradient : NSObject {
@public
    CGColorSpaceRef _colorSpace;
    size_t _count;
    size_t _componentsPerColor;
    CGFloat *_components;
    CGFloat *_locations;
}
@end

@implementation CGGradient
-(void)dealloc {
    if (_colorSpace != NULL) CFRelease(_colorSpace);
    if (_components != NULL) free(_components);
    if (_locations != NULL) free(_locations);
    [super dealloc];
}
@end

CGGradientRef CGGradientCreateWithColorComponents(CGColorSpaceRef colorSpace,
        const CGFloat components[], const CGFloat locations[], size_t count) {
    if (colorSpace == NULL || components == NULL || count == 0)
        return NULL;

    CGGradient *self = [CGGradient alloc];
    self->_colorSpace = (CGColorSpaceRef)CFRetain(colorSpace);
    self->_count = count;
    self->_componentsPerColor = CGColorSpaceGetNumberOfComponents(colorSpace) + 1;
    size_t n = self->_componentsPerColor * count;
    self->_components = (CGFloat *)malloc(n * sizeof(CGFloat));
    if (self->_components == NULL) { [self release]; return NULL; }
    memcpy(self->_components, components, n * sizeof(CGFloat));

    self->_locations = (CGFloat *)malloc(count * sizeof(CGFloat));
    if (self->_locations == NULL) { [self release]; return NULL; }
    if (locations != NULL) {
        memcpy(self->_locations, locations, count * sizeof(CGFloat));
    } else {
        for (size_t i = 0; i < count; i++)
            self->_locations[i] = (count == 1) ? 0.0 : (CGFloat)i / (CGFloat)(count - 1);
    }
    return (CGGradientRef)self;
}

CGGradientRef CGGradientCreateWithColors(CGColorSpaceRef colorSpace,
        CFArrayRef colors, const CGFloat locations[]) {
    CFIndex i, count = CFArrayGetCount(colors);
    size_t numberOfComponents = CGColorSpaceGetNumberOfComponents(colorSpace) + 1;
    CGFloat components[count * numberOfComponents];

    for (i = 0; i < count; i++) {
        CGColorRef color = (CGColorRef)CFArrayGetValueAtIndex(colors, i);
        size_t check = CGColorGetNumberOfComponents(color);
        size_t j;
        if (check == numberOfComponents) {
            const CGFloat *copy = CGColorGetComponents(color);
            for (j = 0; j < numberOfComponents; j++)
                components[i * numberOfComponents + j] = copy[j];
        } else {
            NSLog(@"CGGradientCreateWithColors, color spaces don't match, conversion not implemented");
            for (j = 0; j < numberOfComponents; j++)
                components[i * numberOfComponents + j] = 0;
        }
    }
    return CGGradientCreateWithColorComponents(colorSpace, components, locations, (size_t)count);
}

void CGGradientRelease(CGGradientRef self) {
    if (self == NULL) return;
    CFRelease(self);
}

CGGradientRef CGGradientRetain(CGGradientRef self) {
    if (self == NULL) return NULL;
    return (CGGradientRef)CFRetain(self);
}
