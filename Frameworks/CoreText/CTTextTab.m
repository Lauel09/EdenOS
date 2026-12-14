/* SPDX-License-Identifier: MPL-2.0 */
#import <CoreText/CTTextTab.h>
#import <CoreText/CTInternal.h>

const CFStringRef kCTTabColumnTerminatorsAttributeName = (CFStringRef)@"NSTabColumnTerminatorsAttributeName";

@interface _EdenCTTextTab : NSObject {
@public
    CTTextAlignment _alignment;
    double _location;
    CFDictionaryRef _options;
}
- initWithAlignment:(CTTextAlignment)alignment location:(double)location options:(CFDictionaryRef)options;
@end

@implementation _EdenCTTextTab
- initWithAlignment:(CTTextAlignment)alignment location:(double)location options:(CFDictionaryRef)options {
    self = [super init];
    _alignment = alignment;
    _location = location;
    _options = options ? (CFDictionaryRef)CFRetain(options) : NULL;
    return self;
}
- (void)dealloc {
    if (_options) CFRelease(_options);
    [super dealloc];
}
@end

CFTypeID CTTextTabGetTypeID(void) { return (CFTypeID)_EdenCTTextTabTypeID; }

CTTextTabRef CTTextTabCreate(CTTextAlignment alignment, double location, CFDictionaryRef options) {
    return (CTTextTabRef)[[_EdenCTTextTab alloc] initWithAlignment:alignment location:location options:options];
}

CTTextAlignment CTTextTabGetAlignment(CTTextTabRef tab) {
    _EdenCTTextTab *t = (_EdenCTTextTab *)tab;
    return t ? t->_alignment : kCTTextAlignmentLeft;
}

double CTTextTabGetLocation(CTTextTabRef tab) {
    _EdenCTTextTab *t = (_EdenCTTextTab *)tab;
    return t ? t->_location : 0;
}

CFDictionaryRef CTTextTabGetOptions(CTTextTabRef tab) {
    _EdenCTTextTab *t = (_EdenCTTextTab *)tab;
    return t ? t->_options : NULL;
}
